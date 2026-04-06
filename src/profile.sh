#!/usr/bin/env bash
set -e

make profile.exe

sudo perf record -F 9999 -g --call-graph dwarf ./profile.exe
sudo perf script | ./stackcollapse-perf.pl | ./flamegraph.pl > perf.svg
