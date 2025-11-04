CC = gcc
CFLAGS = -Wall -Wextra -O2 -g
LDFLAGS = -lrocksdb -lpthread -ldl -lm

SRCDIR = src
OBJDIR = .libs
SERVER = demo-server
CLIENT = demo-client

SERVER_SRC = $(SRCDIR)/demo-server.c
CLIENT_SRC = $(SRCDIR)/demo-client.c

SERVER_OBJ = $(OBJDIR)/demo-server.o
CLIENT_OBJ = $(OBJDIR)/demo-client.o

all: $(OBJDIR) $(SERVER) $(CLIENT)

$(OBJDIR):
	mkdir -p $(OBJDIR)

$(SERVER): $(SERVER_OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(CLIENT): $(CLIENT_OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(SERVER_OBJ): $(SERVER_SRC) | $(OBJDIR)
	$(CC) $(CFLAGS) -c -o $@ $<

$(CLIENT_OBJ): $(CLIENT_SRC) | $(OBJDIR)
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf $(OBJDIR) $(SERVER) $(CLIENT)

.PHONY: all clean

