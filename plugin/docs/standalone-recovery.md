# Recover unsaved rig settings

In the desktop standalone app, open **Plugin Settings**, turn on **Advanced
Tools**, then turn on **Back Up Rig Edits**. Both switches default to off.
The app checks for edits every 15 seconds. Opening the app, enabling backups,
selecting a clean preset and changing monitoring controls leave the previous
backup alone. Changes since the last successful check can be lost.

To recover after an interruption, open **Plugin Settings**. Choose **Restore
Rig Backup** for the latest copy. If the app has already backed up new edits
since you reopened it, choose **Restore Previous Session** for the copy that
was current when you opened the app. Check the date and time, then choose
**Restore**. **Cancel** or Escape keeps the current rig. The restored settings
have no preset name. **Undo** returns to the previous chain and faceplate
settings. Save a preset under a new name to keep the result. The normal
standalone startup and shutdown behavior is unchanged.

Only one standalone window can update a backup directory at a time.
If another window owns it, Plugin Settings reports that backups are paused.
You can still restore a copy. After the other window closes, the next check
can save pending edits. An uninterrupted pedal adjustment is captured even
before the gesture ends. Undoing a restore also reinstates a stereo input
if the recovered branch forced it to Left.

The TONE3000 application data folder beside `Presets` holds up to two files.
`standalone-recovery.bin` tracks your latest edits. The first update in a
new session copies the existing valid backup to
`standalone-recovery-previous.bin`, replacing any older copy. Further edits
in that session update only the latest file. Sessions without edits keep both
copies. Turning off either switch stops updates and leaves existing copies
available for restore. To remove the copies, turn off backups and delete both
files.

If **Advanced Tools** is hidden, the backup switch remains visible while
enabled so you can switch it off. Turn on **Advanced Tools** to resume.
Backups wait for models to load. If a model fails, retry it or remove it
before the next check. A failed write leaves the latest good copy in place.

The file includes chain routing, block settings, tone metadata, model
references and preset parameters. It omits model and artwork bytes, audio
device settings, MIDI bindings and window preferences. Local files must
remain readable. The automatic cleanup of `LocalModels` keeps files named by
either valid backup, including when a plugin runs the cleanup in your DAW.
Catalog models may require sign-in and network access.
Use **Export Presets** for a portable archive that includes models.

The message thread captures the compact settings used for undo. A worker
checks local model references, writes a temporary sibling and verifies its
length, checksum and structure before replacing the backup. A damaged file
or missing local model stops recovery before changing the current rig.
Only the desktop standalone creates and restores these files.
