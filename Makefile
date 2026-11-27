CC = gcc
CFLAGS = -Wall -Wextra -g

MyShell: MyShell.c
	$(CC) $(CFLAGS) MyShell.c -o MyShell -lreadline

clean:
	rm -f MyShell