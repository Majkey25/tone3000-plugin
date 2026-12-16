# Recover unsaved rig settings

In the desktop standalone app, open **Plugin Settings**, turn on **Advanced
Tools**, then turn on **Back Up Rig Edits**. Both switches default to off.
The app checks for edits every 15 seconds. Opening the app, enabling backups,
selecting a clean preset and changing monitoring controls leave the previous
backup alone. Changes since the last successful check can be lost.

To recover after an interruption, open **Plugin Settings** before editing
again. With **Advanced Tools** on, choose **Restore Rig Backup**, check the
date and time, then choose **Restore**. Cancel keeps the current rig. The
restored settings have no preset name. **Undo** returns to the previous chain
and faceplate settings. Save a preset under a new name to keep the result.
The normal standalone startup and shutdown behavior is unchanged.

The app keeps one rolling file, `standalone-recovery.bin`, in the TONE3000
application data folder beside `Presets`. Turning off either switch stops
updates and leaves the file available. To remove the copy, turn off backups
and delete that file. A later successful backup replaces the earlier one.

The file includes chain routing, block settings, tone metadata, model
references and preset parameters. It omits model and artwork bytes, audio
device settings, MIDI bindings and window preferences. Local files must
remain readable. Catalog models may require sign-in and network access.
Use **Export Presets** for a portable archive that includes models.

The message thread captures the compact settings used for undo. A worker
checks local model references, writes a temporary sibling and verifies its
length, checksum and structure before replacing the backup. A damaged file
or missing local model stops recovery before changing the current rig.
The plugin formats and the iOS app do not use this feature.
