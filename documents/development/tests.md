# Tests

There is no test program of its own. To see that a change has altered nothing, run some programs before and after, and compare the files :

```
build/enterprise -headless -storage disks -speed 0 -frames 4000 -com "com/game.com" -screenshot 1.ppm -dump 1.mem -wav 1.wav
```

It is the same every time : the last frame is always drawn, and the sound is counted in frames. `-type` types into BASIC, so a program can be entered and run. Several can be run at once. Ten take 15 seconds.

`python3 source/scripts/control.py -r` tries everything else, with the emulator started with `-control`.
