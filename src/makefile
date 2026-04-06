CC=gcc
LD=gcc
CFLAGS_COMMON=-Wall -pedantic -Wextra
CFLAGS_RELEASE=-O2
CFLAGS_DEBUG=-g -O0 -fsanitize=address -fno-omit-frame-pointer
CFLAGS_PROFILE=-g -fno-omit-frame-pointer
LDFLAGS=
LDFLAGS_DEBUG=-fsanitize=address
LDFLAGS_PROFILE=-rdynamic

EXEC=project.exe debug.exe profile.exe
OBJECTS=binary_buddy.o main.o
DEBUG_OBJECTS=binary_buddy_debug.o main_debug.o
PROFILE_OBJECTS=binary_buddy_profile.o main_profile.o

all: $(EXEC)

project.exe: $(OBJECTS)
	$(LD) -o $@ $^ $(LDFLAGS)

debug.exe: $(DEBUG_OBJECTS)
	$(LD) -o $@ $^ $(LDFLAGS) $(LDFLAGS_DEBUG)

profile.exe: $(PROFILE_OBJECTS)
	$(LD) -o $@ $^ $(LDFLAGS) $(LDFLAGS_PROFILE)

binary_buddy.o: binary_buddy.c binary_buddy.h buddy_size.h
	$(CC) -o $@ -c binary_buddy.c $(CFLAGS_COMMON) $(CFLAGS_RELEASE)

main.o: main.c binary_buddy.h buddy_size.h
	$(CC) -o $@ -c main.c $(CFLAGS_COMMON) $(CFLAGS_RELEASE)

binary_buddy_debug.o: binary_buddy.c binary_buddy.h buddy_size.h
	$(CC) -o $@ -c binary_buddy.c $(CFLAGS_COMMON) $(CFLAGS_DEBUG)

main_debug.o: main.c binary_buddy.h buddy_size.h
	$(CC) -o $@ -c main.c $(CFLAGS_COMMON) $(CFLAGS_DEBUG)

binary_buddy_profile.o: binary_buddy.c binary_buddy.h buddy_size.h
	$(CC) -o $@ -c binary_buddy.c $(CFLAGS_COMMON) $(CFLAGS_RELEASE) $(CFLAGS_PROFILE)

main_profile.o: main.c binary_buddy.h buddy_size.h
	$(CC) -o $@ -c main.c $(CFLAGS_COMMON) $(CFLAGS_RELEASE) $(CFLAGS_PROFILE)

group_06.tar.gz: binary_buddy.c binary_buddy.h
	tar -zcvf group_06.tar.gz $^

clean:
	-rm *.o *.exe
