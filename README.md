# TabLogicDAW (macOS v1 — Steps 1 & 2)

Built with **Tracktion Engine** on **JUCE** (using Tracktion Engine's bundled JUCE submodule so versions always match).

## Run on your M4 Mac

1. Unzip this folder to `~/Code/TabLogicDAW`.
2. In Terminal:

```bash
cd ~/Code/TabLogicDAW
chmod +x build.sh
./build.sh --run
```

> First run clones `tracktion_engine` (with JUCE submodule) and compiles Release for `arm64`. Subsequent builds take seconds.

## Step 2 Test Checklist (Plugin Hosting)

1. Click **Scan AU + VST3** (uses a dead-man's-pedal file so any crashing plugin is skipped safely on retry).
2. Type `Waves`, `UAD`, or `Keyscape` in the filter box.
3. Double-click a plugin (or select + **Load on Track 1**), then click **Open Plugin GUI**.
4. Change a preset/parameter in the plugin GUI, click **Save State (.xml)**, change the parameter again, then click **Load State (.xml)** to confirm preset recall.

Once Step 1 & Step 2 pass on your Mac, reply with any errors (or "Step 2 works") and we'll move to **Step 3: Timeline / Mixer / Record**.
