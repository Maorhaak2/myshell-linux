# MyShell — Custom Unix-like Shell in C

## Overview
**MyShell** is a custom implementation of a Unix-like shell written in **C**, designed to run in a **Linux environment** (or WSL on Windows).  
It extends a basic command interpreter with support for **pipelines (`|`)**, **I/O redirection (`<`, `>`)**, **process management**, and a **command history mechanism**.

---

## Features
- **Pipelines**  
  Execute commands connected with a single pipe (e.g., `ls | wc -l`).  
  Supports combining pipelines with redirection (e.g., `cat < in.txt | tail -n 2 > out.txt`).

- **I/O Redirection**  
  Redirect input and output using `<` (input) and `>` (output).

- **Process Management (Job Control)**  
  Built-in commands to manage child processes launched by the shell:  
  - `procs` — list running, suspended, and terminated processes  
  - `halt <pid>` — suspend a process (`SIGTSTP`)  
  - `wakeup <pid>` — resume a suspended process (`SIGCONT`)  
  - `ice <pid>` — terminate a process (`SIGINT`)

- **Command History (HISTLEN = 20)**  
  - `hist` — print recent commands  
  - `!!` — repeat the last command  
  - `!n` — repeat command number *n* from history  

---

## Build & Run

> **Environment:** Linux (or Windows with WSL)  
> **Requirements:** `gcc`, `make`

```bash
# build myshell
make              # produces ./myshell

# run the shell
./myshell

# compile the looper
gcc -Wall -Wextra -std=c11 -g -o looper looper.c