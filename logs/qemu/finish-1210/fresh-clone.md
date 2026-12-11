# Fresh clone c698fbb, 2026-12-10 (host: Linux x86_64; QNX SDP 8.0 build 141)
Run before d6d81af/8796e6f (compiled sensorwatch); the qcc build of 8796e6f was re-checked on 10 Dec: 13 targets, 0 warnings.
## host ctest
    Start 5: target_files
5/9 Test #5: target_files .....................   Passed    0.12 sec
    Start 6: qnx_static
6/9 Test #6: qnx_static .......................   Passed    0.03 sec
    Start 7: replay_courtyard
7/9 Test #7: replay_courtyard .................   Passed   40.27 sec
    Start 8: replay_parity
8/9 Test #8: replay_parity ...................   Passed    0.03 sec
    Start 9: panel
9/9 Test #9: panel ............................   Passed    0.41 sec

100% tests passed, 0 tests failed out of 9

Total Test time (real) =  43.15 sec
## qcc builds
x86_64 rc 0, aarch64le rc 0, 0 lines matching warning|error in build logs; secpolcompile rc 0
## IFS
make_ifs_P20.sh (fixed) into empty dir: 'ok: .../ifs-P20.bin (69 files extracted, -P 20)'
## deploy (deploy.sh unlink-then-unpack, over running binaries, no Resource busy)
installed 24 files; on-target md5 == build: estopd 7ac1e22c zonewatch 37474546 gpiosim a6092838 guardpanel f7509c23 estopctl c0cfcabd secpol-qsti.bin d027fc26
## after root shutdown -S reboot (1 GB VM, procnto -P 20)
BootTime 05:41:41 UTC, FreeMem 438MB/1023MB, /proc/boot/secpol.bin -> /usr/share/guardline/secpol-qsti.bin, SLM runs gpiosim estopd zonewatch guardpanel, /dev/estop STOPPED power-up, permits ok 679 rejected 0
## GL_SLM=1 failsafe.py 1: camera-stall 167.85 ms, vision-hang 110.18, vision-crash 1.93, driver-kill 119.31; 4/4 released
