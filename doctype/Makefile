SHELL=/bin/sh
#
# Compiler
#
CC=g++

#
# Compiler Flags
#
# Uncomment the appropriate entry
#
#CFLAGS=-g -std=c++17 -DUNIX -Wall -Dfar=

#CFLAGS=-std=c++17 -DUNIX -O2
#CFLAGS=-g -std=c++17 -DUNIX -Wall -O2
CFLAGS=-g -std=c++17 -DUNIX -Wall -D__CSTRING__

#
# Source Files Directory
#
# Where are search engine sources located?
#
SRC_DIR=../src

# 
# That should be all you need to configure
#

OBJ= dtconf.o

H=

INC= 

RM= rm -f

all: $(OBJ) dtconf ../src/dtreg.hxx

# dtconf also makes src/Makefile out of src/Makefile.000.
../src/dtreg.hxx: dtconf dtconf.inf ../src/Makefile.000
	./dtconf

dtconf.o:$(H) dtconf.cxx
	$(CC) $(CFLAGS) $(INC) -o $@ -c dtconf.cxx

dtconf:$(OBJ) dtconf.cxx
	$(CC) $(CFLAGS) -o $@ $(OBJ)
	./$@

clean:
	$(RM) *~ *.o core dtconf ../src/dtreg.hxx ../src/dtreg.cxx

build:
	make -i clean
	make all
