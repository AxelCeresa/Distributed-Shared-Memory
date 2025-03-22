PROGNAME=client_init
CC=gcc
# ajouter les flags sécurisés
CFLAGS=-Wall -Wextra -Werror \
        -pie -fPIE \
	-DFORTIFY_SOURCE=2 -O1 \
	-fstack-protector
LDFLAGS=-Wl,-z,relro -Wl,-z,now

#precider explicitement les fichier sources .c et .h
SOURCES=queue.c comm.c client_init.c
INCLUDES_FILES=queue.h comm.h
INCLUDES=
OBJS=$(SOURCES:.c=.o)

LIBS=-lm

all: $(PROGNAME)

$(PROGNAME): $(OBJS)
	$(CC) $(CFLAGS) $(INCLUDES) -o $(PROGNAME) $(OBJS) $(LDFLAGS) $(LIBS)

# includes en dépendances
%.o:%.c $(INCLUDES_FILES)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

.PHONY: clean

clean:
	rm -f *~ core $(OBJS) $(PROGNAME)
