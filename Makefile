CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
WIN_LIBS = -mwindows -lgdi32 -lcomctl32 -lcomdlg32 -lshell32 -lm

all: processlab.exe test_scheduler.exe

processlab.exe: main.c scheduler.c scheduler.h
	$(CC) $(CFLAGS) main.c scheduler.c -o processlab.exe $(WIN_LIBS)

test_scheduler.exe: test_scheduler.c scheduler.c scheduler.h
	$(CC) $(CFLAGS) test_scheduler.c scheduler.c -o test_scheduler.exe -lm

test: test_scheduler.exe
	./test_scheduler.exe

clean:
	if exist processlab.exe del /Q processlab.exe & if exist test_scheduler.exe del /Q test_scheduler.exe

.PHONY: all test clean
