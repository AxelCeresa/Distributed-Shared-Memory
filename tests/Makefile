SRC = ../src
obj = $(SRC)/message_send.o $(SRC)/message_receive.o $(SRC)/network.o $(SRC)/thread_fn.o $(SRC)/dsm.o utils.o
DEBUG=no


ifeq ($(DEBUG),yes)
	FLAGS = -Wall -g -O0 -pthread
else
	FLAGS = -Wall -O3 -DNDEBUG -pthread
endif


all: app_thread app_local_sites calc_local_sites app_distant_sites

app_thread : app_thread.o utils.o src
	gcc $(FLAGS) -o $@ app_thread.o $(obj)

app_local_sites : app_local_sites.o calc_local_sites utils.o src
	gcc $(FLAGS) -o $@ app_local_sites.o $(obj)

calc_local_sites : calc_local_sites.o utils.o src
	gcc $(FLAGS) -o $@ calc_local_sites.o $(obj)

app_distant_sites : app_distant_sites.o utils.o src
	gcc $(FLAGS) -o $@ app_distant_sites.o $(obj)

utils.o: utils.c utils.h
	gcc -o $@ -c $< $(FLAGS)

%.o: %.c
	gcc -o $@ -c $< $(FLAGS)

src:
	@cd $(SRC) && $(MAKE)

clean:
	@cd $(SRC) && $(MAKE) clean
	@if [ -e app_distant_sites ]; then rm app_distant_sites; rm app_distant_sites.o; fi;
	@if [ -e app_local_sites ]; then rm app_local_sites; rm app_local_sites.o; fi;
	@if [ -e calc_local_sites ]; then rm calc_local_sites; rm calc_local_sites.o; fi;
	@if [ -e app_thread ]; then rm app_thread; rm app_thread.o; fi;
	@if [ -e utils.o ]; then rm utils.o; fi;

.PHONY: all src clean
