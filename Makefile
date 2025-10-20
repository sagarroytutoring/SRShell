# Don't print the commands unless explicitly requested with `make V=1`
ifneq ($(V),1)
Q = @
endif

app := srshell

CC = gcc
CFLAGS := -Wall -Werror -Wextra -Wno-implicit-fallthrough

ifneq ($(D),1)
CFLAGS	+= -O3
else
CFLAGS	+= -g
endif

# Current directory
CUR_PWD := $(shell pwd)

objs := $(patsubst %,%.o,$(programs))

all: $(app)

# Generic rule for compiling objects
%.o: %.c
	@echo "CC	$@"
	$(Q)$(CC) $(CFLAGS) -c -o $@ $<

# Cleaning rule
clean:
	@echo "CLEAN	$(CUR_PWD)"
	$(Q)rm -rf $(app)
