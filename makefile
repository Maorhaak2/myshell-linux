all: mypipeline myshell

mypipeline: mypipeline.c
	gcc -Wall -g -o mypipeline mypipeline.c

myshell: myshell.c
	gcc -Wall -g -o myshell myshell.c LineParser.c

memorycheck: myshell
	valgrind --leak-check=full --show-leak-kinds=all ./myshell

valgrind-mypipeline: mypipeline
	valgrind --leak-check=full --show-leak-kinds=all ./mypipeline

clean:
	rm -f mypipeline myshell
