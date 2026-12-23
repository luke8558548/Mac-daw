#include "LiveBluetoothRemote.h"

#if JUCE_MAC
#import <Foundation/Foundation.h>
#import <CoreBluetooth/CoreBluetooth.h>
#include <atomic>
#include <deque>
#include <mutex>
#include <vector>

static NSString* const kTabLogicServiceUuid = @"7A810001-4C55-4B45-4441-574C49564500";
static NSString* const kTabLogicCmdCharUuid = @"7A810002-4C55-4B45-4441-574C49564500";
static NSString* const kTabLogicSttCharUuid = @"7A810003-4C55-4B45-4441-574C49564500";

@interface TabLogicBleDelegate : NSObject <CBPeripheralManagerDelegate>
@property (nonatomic, assign) LiveBluetoothRemote* owner;
@property (nonatomic, strong) CBPeripheralManager* peripheralManager;
@property (nonatomic, strong) CBMutableCharacteristic* cmdChar;
@property (nonatomic, strong) CBMutableCharacteristic* stateChar;
@property (nonatomic, strong) NSMutableSet<CBCentral*>* subscribedCentrals;
@property (nonatomic, assign) BOOL wantAdvertising;
@property (nonatomic, assign) BOOL serviceAdded;
@property (nonatomic, assign) BOOL advertisingActive;
@property (nonatomic, copy)   NSString* statusDesc;
@end

struct LiveBluetoothRemote::Impl
{
    TabLogicBleDelegate* delegate = nil;
    dispatch_queue_t bleQueue = nullptr;
    std::mutex txMutex;
    std::string lastJson;
    std::deque<std::vector<uint8_t>> pendingChunks;
    std::atomic<int> connectedCount { 0 };
    std::atomic<bool> advertising { false };

    void flushChunksLocked (TabLogicBleDelegate* del)
    {
        if (del == nil || del.peripheralManager == nil || del.stateChar == nil)
            return;
        if (del.subscribedCentrals.count == 0)
        {
            pendingChunks.clear();
            return;
        }
        while (! pendingChunks.empty())
        {
            const auto& chunk = pendingChunks.front();
            NSData* data = [NSData dataWithBytes:chunk.data() length:chunk.size()];
            BOOL sent = [del.peripheralManager updateValue:data
                                         forCharacteristic:del.stateChar
                                      onSubscribedCentrals:nil];
            if (! sent)
                break; // Wait for peripheralManagerIsReadyToUpdateSubscribers:
            pendingChunks.pop_front();
        }
    }
};

@implementation TabLogicBleDelegate

- (instancetype)initWithOwner:(LiveBluetoothRemote*)ownerPtr
{
    self = [super init];
    if (self)
    {
        _owner = ownerPtr;
        _subscribedCentrals = [NSMutableSet set];
        _wantAdvertising = NO;
        _serviceAdded = NO;
        _advertisingActive = NO;
        _statusDesc = @"Bluetooth Initializing...";
    }
    return self;
}

- (void)setupServiceIfNeeded
{
    if (self.serviceAdded || self.peripheralManager.state != CBManagerStatePoweredOn)
        return;

    CBUUID* svcUuid = [CBUUID UUIDWithString:kTabLogicServiceUuid];
    CBUUID* cmdUuid = [CBUUID UUIDWithString:kTabLogicCmdCharUuid];
    CBUUID* sttUuid = [CBUUID UUIDWithString:kTabLogicSttCharUuid];

    self.cmdChar = [[CBMutableCharacteristic alloc]
        initWithType:cmdUuid
          properties:(CBCharacteristicPropertyWrite | CBCharacteristicPropertyWriteWithoutResponse)
               value:nil
         permissions:CBAttributePermissionsWriteable];

    self.stateChar = [[CBMutableCharacteristic alloc]
        initWithType:sttUuid
          properties:(CBCharacteristicPropertyRead | CBCharacteristicPropertyNotify)
               value:nil
         permissions:CBAttributePermissionsReadable];

    CBMutableService* service = [[CBMutableService alloc] initWithType:svcUuid primary:YES];
    service.characteristics = @[ self.cmdChar, self.stateChar ];
    [self.peripheralManager addService:service];
    self.serviceAdded = YES;
}

- (void)startAdvIfReady
{
    if (! self.wantAdvertising || self.peripheralManager.state != CBManagerStatePoweredOn)
        return;

    [self setupServiceIfNeeded];

    if (! self.peripheralManager.isAdvertising)
    {
        CBUUID* svcUuid = [CBUUID UUIDWithString:kTabLogicServiceUuid];
        [self.peripheralManager startAdvertising:@{
            CBAdvertisementDataLocalNameKey: @"Prosody Stage",
            CBAdvertisementDataServiceUUIDsKey: @[ svcUuid ]
        }];
    }
}

- (void)peripheralManagerDidUpdateState:(CBPeripheralManager*)peripheral
{
    switch (peripheral.state)
    {
        case CBManagerStatePoweredOn:
            self.statusDesc = @"Bluetooth Ready";
            [self startAdvIfReady];
            break;
        case CBManagerStatePoweredOff:
            self.statusDesc = @"Bluetooth Off (Enable in macOS Settings)";
            self.advertisingActive = NO;
            break;
        case CBManagerStateUnauthorized:
            self.statusDesc = @"Bluetooth Permission Needed (Privacy -> Bluetooth)";
            self.advertisingActive = NO;
            break;
        case CBManagerStateUnsupported:
            self.statusDesc = @"Bluetooth LE Not Supported";
            self.advertisingActive = NO;
            break;
        case CBManagerStateUnknown:
        case CBManagerStateResetting:
        default:
            self.statusDesc = @"Bluetooth Initializing...";
            break;
    }
}

- (void)peripheralManagerDidStartAdvertising:(CBPeripheralManager*)peripheral error:(NSError*)error
{
    (void) peripheral;
    if (error != nil)
    {
        self.statusDesc = [NSString stringWithFormat:@"BLE Error: %@", error.localizedDescription];
        self.advertisingActive = NO;
    }
    else
    {
        self.advertisingActive = YES;
        self.statusDesc = @"BLE Advertising as 'Prosody Stage'";
    }
}

- (void)peripheralManager:(CBPeripheralManager*)peripheral
                  central:(CBCentral*)central
didSubscribeToCharacteristic:(CBCharacteristic*)characteristic
{
    (void) peripheral;
    (void) characteristic;
    [self.subscribedCentrals addObject:central];
    if (self.owner != nullptr)
    {
        auto* ownerPtr = self.owner;
        juce::MessageManager::callAsync ([ownerPtr]
        {
            if (ownerPtr->onCommand)
                ownerPtr->onCommand ("sync", {}, {});
        });
    }
}

- (void)peripheralManager:(CBPeripheralManager*)peripheral
                  central:(CBCentral*)central
didUnsubscribeFromCharacteristic:(CBCharacteristic*)characteristic
{
    (void) peripheral;
    (void) characteristic;
    [self.subscribedCentrals removeObject:central];
}

- (void)peripheralManager:(CBPeripheralManager*)peripheral
    didReceiveReadRequest:(CBATTRequest*)request
{
    if ([request.characteristic.UUID isEqual:self.stateChar.UUID])
    {
        NSData* data = [@"{}" dataUsingEncoding:NSUTF8StringEncoding];
        if (request.offset <= data.length)
        {
            request.value = [data subdataWithRange:NSMakeRange (request.offset, data.length - request.offset)];
            [peripheral respondToRequest:request withResult:CBATTErrorSuccess];
        }
        else
        {
            [peripheral respondToRequest:request withResult:CBATTErrorInvalidOffset];
        }
    }
    else
    {
        [peripheral respondToRequest:request withResult:CBATTErrorAttributeNotFound];
    }
}

- (void)peripheralManager:(CBPeripheralManager*)peripheral
  didReceiveWriteRequests:(NSArray<CBATTRequest*>*)requests
{
    for (CBATTRequest* req in requests)
    {
        if ([req.characteristic.UUID isEqual:self.cmdChar.UUID] && req.value != nil && self.owner != nullptr)
        {
            NSData* nonNullData = (NSData* _Nonnull) req.value;
            NSString* raw = [[NSString alloc] initWithData:nonNullData encoding:NSUTF8StringEncoding];
            if (raw != nil)
            {
                const juce::String payload ([raw UTF8String]);
                auto* ownerPtr = self.owner;
                juce::MessageManager::callAsync ([ownerPtr, payload]
                {
                    if (! ownerPtr->onCommand)
                        return;
                    for (const auto& line : juce::StringArray::fromLines (payload))
                    {
                        const auto trimmed = line.trim();
                        if (trimmed.isEmpty()) continue;
                        auto parts = juce::StringArray::fromTokens (trimmed, ":", "");
                        const auto cmd = parts.size() > 0 ? parts[0] : juce::String();
                        const auto a1  = parts.size() > 1 ? parts[1] : juce::String();
                        const auto a2  = parts.size() > 2 ? parts[2] : juce::String();
                        if (cmd.isNotEmpty())
                            ownerPtr->onCommand (cmd, a1, a2);
                    }
                });
            }
        }
    }
    if (CBATTRequest* first = requests.firstObject)
        [peripheral respondToRequest:first withResult:CBATTErrorSuccess];
}

- (void)peripheralManagerIsReadyToUpdateSubscribers:(CBPeripheralManager*)peripheral
{
    (void) peripheral;
    // Handled via notification on bleQueue by owner
}

@end

// Bridge ready-to-update callback cleanly into Impl
@interface TabLogicBleDelegate (FlushBridge)
- (void)setImplPtr:(LiveBluetoothRemote::Impl*)ptr;
@end

static std::mutex gImplMapMutex;
static std::map<const void*, LiveBluetoothRemote::Impl*> gImplMap;

@implementation TabLogicBleDelegate (FlushBridge)
- (void)setImplPtr:(LiveBluetoothRemote::Impl*)ptr
{
    std::lock_guard<std::mutex> lk (gImplMapMutex);
    if (ptr != nullptr) gImplMap[(__bridge const void*) self] = ptr;
    else                gImplMap.erase ((__bridge const void*) self);
}
@end

// Subclass delegate so peripheralManagerIsReadyToUpdateSubscribers flushes Impl queue directly
@interface TabLogicBleDelegateImpl : TabLogicBleDelegate
@end

@implementation TabLogicBleDelegateImpl
- (void)peripheralManager:(CBPeripheralManager*)peripheral
                  central:(CBCentral*)central
didSubscribeToCharacteristic:(CBCharacteristic*)characteristic
{
    [super peripheralManager:peripheral central:central didSubscribeToCharacteristic:characteristic];
    std::lock_guard<std::mutex> lk (gImplMapMutex);
    if (auto it = gImplMap.find ((__bridge const void*) self); it != gImplMap.end())
        it->second->connectedCount.store (static_cast<int> (self.subscribedCentrals.count));
}

- (void)peripheralManager:(CBPeripheralManager*)peripheral
                  central:(CBCentral*)central
didUnsubscribeFromCharacteristic:(CBCharacteristic*)characteristic
{
    [super peripheralManager:peripheral central:central didUnsubscribeFromCharacteristic:characteristic];
    std::lock_guard<std::mutex> lk (gImplMapMutex);
    if (auto it = gImplMap.find ((__bridge const void*) self); it != gImplMap.end())
        it->second->connectedCount.store (static_cast<int> (self.subscribedCentrals.count));
}

- (void)peripheralManagerDidStartAdvertising:(CBPeripheralManager*)peripheral error:(NSError*)error
{
    [super peripheralManagerDidStartAdvertising:peripheral error:error];
    std::lock_guard<std::mutex> lk (gImplMapMutex);
    if (auto it = gImplMap.find ((__bridge const void*) self); it != gImplMap.end())
        it->second->advertising.store (self.advertisingActive == YES);
}

- (void)peripheralManagerIsReadyToUpdateSubscribers:(CBPeripheralManager*)peripheral
{
    (void) peripheral;
    LiveBluetoothRemote::Impl* p = nullptr;
    {
        std::lock_guard<std::mutex> lk (gImplMapMutex);
        if (auto it = gImplMap.find ((__bridge const void*) self); it != gImplMap.end())
            p = it->second;
    }
    if (p != nullptr)
    {
        std::lock_guard<std::mutex> tx (p->txMutex);
        p->flushChunksLocked (self);
    }
}
@end

LiveBluetoothRemote::LiveBluetoothRemote()
    : impl (std::make_unique<Impl>())
{
    impl->bleQueue = dispatch_queue_create ("nz.activatemusic.tablogiclive.ble", DISPATCH_QUEUE_SERIAL);
    impl->delegate = [[TabLogicBleDelegateImpl alloc] initWithOwner:this];
    [impl->delegate setImplPtr:impl.get()];
    impl->delegate.peripheralManager = [[CBPeripheralManager alloc]
        initWithDelegate:impl->delegate
                   queue:impl->bleQueue
                 options:@{ CBPeripheralManagerOptionShowPowerAlertKey: @NO }];
}

LiveBluetoothRemote::~LiveBluetoothRemote()
{
    stopAdvertising();
    if (impl != nullptr && impl->delegate != nil)
    {
        impl->delegate.owner = nullptr;
        [impl->delegate setImplPtr:nullptr];
        impl->delegate.peripheralManager.delegate = nil;
        impl->delegate.peripheralManager = nil;
        impl->delegate = nil;
    }
}

void LiveBluetoothRemote::startAdvertising()
{
    if (impl == nullptr || impl->delegate == nil) return;
    TabLogicBleDelegate* del = impl->delegate;
    dispatch_async (impl->bleQueue, ^{
        del.wantAdvertising = YES;
        [del startAdvIfReady];
    });
}

void LiveBluetoothRemote::stopAdvertising()
{
    if (impl == nullptr || impl->delegate == nil) return;
    TabLogicBleDelegate* del = impl->delegate;
    impl->advertising.store (false);
    dispatch_sync (impl->bleQueue, ^{
        del.wantAdvertising = NO;
        del.advertisingActive = NO;
        if (del.peripheralManager.isAdvertising)
            [del.peripheralManager stopAdvertising];
    });
}

bool LiveBluetoothRemote::isAdvertising() const noexcept
{
    return impl != nullptr && impl->advertising.load();
}

int LiveBluetoothRemote::getConnectedClientCount() const noexcept
{
    return impl != nullptr ? impl->connectedCount.load() : 0;
}

juce::String LiveBluetoothRemote::getStatusText() const
{
    if (impl == nullptr || impl->delegate == nil)
        return "Bluetooth Unavailable";
    const int n = impl->connectedCount.load();
    if (n > 0)
        return "BLE Connected (" + juce::String (n) + " tablet" + (n > 1 ? "s" : "") + ")";
    NSString* s = impl->delegate.statusDesc;
    return s != nil ? juce::String ([s UTF8String]) : "Bluetooth Ready";
}

void LiveBluetoothRemote::updateStateJson (const juce::String& json, bool forceNotify)
{
    if (impl == nullptr || impl->delegate == nil) return;
    if (impl->connectedCount.load() <= 0) return;

    const std::string utf8 (json.toRawUTF8());
    {
        std::lock_guard<std::mutex> lk (impl->txMutex);
        if (! forceNotify && utf8 == impl->lastJson)
            return;
        impl->lastJson = utf8;
    }

    auto* p = impl.get();
    TabLogicBleDelegate* del = impl->delegate;
    dispatch_async (impl->bleQueue, ^{
        if (del.subscribedCentrals.count == 0) return;

        // Compute safest MTU across all subscribed tablets
        NSUInteger maxChunk = 180;
        for (CBCentral* c in del.subscribedCentrals)
        {
            if (c.maximumUpdateValueLength > 20 && c.maximumUpdateValueLength < maxChunk)
                maxChunk = c.maximumUpdateValueLength;
        }
        if (maxChunk < 20) maxChunk = 20;

        // Build framed payload: 0x02 (STX) + JSON UTF-8 + 0x03 (ETX)
        std::vector<uint8_t> framed;
        framed.reserve (utf8.size() + 2);
        framed.push_back (0x02);
        framed.insert (framed.end(), utf8.begin(), utf8.end());
        framed.push_back (0x03);

        std::lock_guard<std::mutex> lk (p->txMutex);
        p->pendingChunks.clear(); // Always prefer freshest stage state!
        for (size_t off = 0; off < framed.size(); off += maxChunk)
        {
            const size_t len = std::min<size_t> (maxChunk, framed.size() - off);
            p->pendingChunks.emplace_back (framed.begin() + static_cast<ptrdiff_t> (off),
                                           framed.begin() + static_cast<ptrdiff_t> (off + len));
        }
        p->flushChunksLocked (del);
    });
}

#else

struct LiveBluetoothRemote::Impl {};
LiveBluetoothRemote::LiveBluetoothRemote() : impl (std::make_unique<Impl>()) {}
LiveBluetoothRemote::~LiveBluetoothRemote() = default;
void LiveBluetoothRemote::startAdvertising() {}
void LiveBluetoothRemote::stopAdvertising() {}
bool LiveBluetoothRemote::isAdvertising() const noexcept { return false; }
int LiveBluetoothRemote::getConnectedClientCount() const noexcept { return 0; }
juce::String LiveBluetoothRemote::getStatusText() const { return "Bluetooth Supported on macOS"; }
void LiveBluetoothRemote::updateStateJson (const juce::String&, bool) {}

#endif
