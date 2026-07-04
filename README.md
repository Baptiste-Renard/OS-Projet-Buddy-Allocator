# Authors
 - Romain Malaise
 - Renard Baptiste

# Buddy Allocator

A **user-space buddy allocator** written in C for our OS course. Buddy allocators are a memory management technique commonly used in operating systems for efficient allocation and deallocation.

## Build

```bash
cd /src
make project.exe   # main binary
make profile.exe   # profiling tool (measures performance)
make debug.exe     # debug version (extra checks and logs, also ready for GDB)
```
