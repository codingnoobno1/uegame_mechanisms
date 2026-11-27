# SaveSystem — Player Progress & Atomic Slot Persistence

- Writes to temporary file + atomic rename (`*.tmp → *.sav/.json`) with previous backup copy (`*.bak`) so crashes mid-save never corrupt player progress.
