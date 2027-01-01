#!/bin/bash
gcc -Os -c maps.c -o maps.o
ar rcs libmaps.a maps.o
gcc -Os -s -fno-ident -fno-asynchronous-unwind-tables -fomit-frame-pointer -o demo main.c -L. -lmaps -lX11 -lGL -lpthread
strip --strip-all demo
rm -f maps.o
