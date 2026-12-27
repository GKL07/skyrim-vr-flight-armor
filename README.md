# Skyrim VR Flight Armor

Smooth, native SKSEVR flight mod for **Skyrim VR** (built for FUS / VRIK / HIGGS / PLANCK load orders).

## Why This Mod?
- **No invisible floor / collision platform:** Drives your character's Havok physics velocity and gravity directly from a native SKSEVR C++ plugin (`CommonLibSSE-NG`). Nothing shakes around you, nearby objects/NPCs are never pushed or lifted, and **telekinesis spells work cleanly mid-flight**.
- **Smooth VR headset steering + hover:** Push the movement stick to fly smoothly in the exact 3D direction your VR headset (HMD) is looking. Release the stick to smoothly brake and hover in mid-air.
- **Three items granted automatically on new game or save load:**
  - **Flight VR** — normal flight speed (`1x`)
  - **Flight VR x2** — double flight speed (`2x`)
  - **Flight VR x5** — 5× flight speed, a short equip gust, and thin peripheral wind streaks that fade in as you accelerate and fade out as you stop. Sprinting engages an 8× boost with stronger wind. The sonic ring and its spatial sound stay behind at the boost location.
  - **x5 impacts** — Fly head-on into a wall or NPC, or dive steeply into solid ground at high speed. The mod places a Skyrim explosion at the contact, using the installed Fireball visual and light with a separate blast sound. It applies no force to nearby objects. At full cruise, a direct hit requests 140 damage, and nearby visible hostiles take up to 95 damage with falloff over 320 game units. Speed and game difficulty affect the result. The player, teammates, ghosts, and essential or protected actors are exempt. The SKSE log records each affected actor’s health before and after impact.
  - All three use **Biped Slot 60** (invisible when worn, zero weight and armor rating). Equip one at a time.
- **Crouch & Sprint support:**
  - **Crouching/Sneaking** (thumbstick, button, or physical VR crouch) slows flight down for precision hovering.
  - **Sprinting** speeds flight up with normal stamina drain.
- **100% safe to install, update, and uninstall mid-game:** Zero Papyrus scripts, zero quests, zero active effects baked into your save.

---

## Requirements (In MO2)
- **SKSEVR**
- **VR Address Library for SKSEVR** (included in FUS)
- *(Optional)* **Skyrim VR ESL Support** (included in FUS; the `.esp` is ESL-flagged so it uses 0 plugin slots, and still works as a normal `.esp` without it)
- *(Optional)* **Dismembering Framework for Skyrim VR** with API 1.0.2 and a compatible asset pack. It handles dismemberment for direct impact victims and fatal shockwave hits when its assets and settings permit. [Dismembering Framework](https://www.nexusmods.com/skyrimspecialedition/mods/126203)

---

## Idiot-Proof MO2 Installation
1. Download the latest `SkyrimVRFlightArmor-*-MO2.zip` from the **Releases** page (or latest GitHub Actions build artifact).
2. In **Mod Organizer 2**, click **Install a new mod from an archive** and select the `.zip` (MO2 will immediately recognize the layout as valid).
3. Enable the mod in the left pane and make sure `SkyrimVRFlightArmor.esp` is enabled in the right pane.
4. Load your save or start a new game. All three flight items are automatically added to Apparel.
5. Equip the tier you want. Unequip it to return to normal gravity.

### Updating / Uninstalling
- **Update.** Close Skyrim VR and replace the old MO2 mod with the new ZIP. Copy over any custom INI settings you want to keep. Existing Flight VR and Flight VR x2 items retain their FormIDs.
- **Uninstall.** Land, unequip the item, save, and exit Skyrim VR. Then disable or remove the mod in MO2. MO2 manages the files as one mod. Shared prerequisites such as VR Address Library stay independently managed.

---

## Customizing Speeds (No Rebuild Needed)
Open `SKSE\Plugins\SkyrimVRFlightArmor.ini` inside the mod folder in Notepad to tweak:
- `fBaseSpeed` (default `7.5`)
- `fFastRingMultiplier` (default `2.0`)
- `fCrouchSpeedMultiplier` (default `0.35`)
- `fSprintSpeedMultiplier` (default `1.8`, for Flight VR and Flight VR x2)
- `fBoostEffectsVolume` (default `0.48`, use `0` to mute Flight VR x5 audio)
- `bSpeedVisuals` (default `true`, controls world-space wind and shockwave visuals)
- `bImpactDamage` (default `true`, controls collision shockwaves, damage, and dismemberment)
- `fSprintStaminaDrainPerSec` (default `14.0`)
- `fAccelerationSmoothing` / `fHoverDecelerationSmoothing`
- `bAutoGrantItems` (`true` / `false`)
