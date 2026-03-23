#!/bin/bash
gcc -c server8.c 
gcc -o server server8.o -lpthread

gcc -c client8.c
gcc -o client client8.o -lpthread