🖥️ MyTerm — Custom X11-Based Terminal Emulator
📘 Overview
MyTerm is a lightweight, custom-built terminal emulator written in C++ using the X11 and Xft libraries.

It supports:
Multiple tabs
Command execution with pipes and redirection
Interactive file autocompletion
Command history and search
MultiWatch (parallel command monitoring)
Keyboard shortcuts (Ctrl+C, Ctrl+Z, etc.)
A simple graphical interface with buttons for tab management
The goal of this project is to demonstrate the integration of system-level command execution, signal handling, and graphical UI rendering within a single X11 window.

⚙️ Features
💡 Core Functionality

Execute shell commands (ls, grep, etc.) directly from the custom terminal
Support for pipes (|), input/output redirection (<, >), and multiline commands (\)
Command history with search and pattern matching
Autocomplete for filenames using Tab
Built-in multiWatch command for monitoring multiple processes simultaneously
Background job management (Ctrl+Z)
Signal handling (Ctrl+C to terminate, Ctrl+Z to suspend)

🪟 Graphical Interface
Built with Xlib and Xft for lightweight UI rendering

Buttons:

+ → Add a new tab
< → Switch to the previous tab
X → Close the current tab
Scrollable output area with dynamic text rendering
Real-time UI refresh for command output

🧩 Class Structure
Class: Terminal

Handles:

X11 display initialization and rendering
Event handling for keyboard and mouse input
Command parsing and execution
Tab and process management

⌨️ Keyboard Shortcuts
Shortcut	Function
Ctrl + C	Interrupt current process
Ctrl + Z	Send process to background
Ctrl + A	Move cursor to line start
Ctrl + E	Move cursor to line end
Ctrl + R	Search command history
Tab	Autocomplete filenames
Esc	Exit terminal
Enter	Execute command
Left / Right Arrow	Move cursor within command line
🧠 Internal Workflows
🔹 Command Execution

Commands are parsed into tokens and executed using execvp().
Piped commands use multiple forks and file descriptor redirection.
Input/output redirections (<, >) are processed using regex extraction.

🔹 MultiWatch

Runs multiple child processes simultaneously.
Each process writes to a temporary file.
poll() monitors all file descriptors.
Output is displayed in real-time with timestamps.

🔹 Autocompletion

Reads current directory via opendir() / readdir().
Matches files with the typed prefix.
Displays multiple match options interactively.

🧱 Build Instructions
🛠️ Requirements
Ensure the following libraries and tools are installed:

sudo apt install g++ libx11-dev libxft-dev libomp-dev
🧩 Compile
g++ main.cpp -o main -I/usr/include/freetype2 -lXft -lX11 -lfreetype

⚠️ Make sure that helper_fun.h and variables.h are in the same directory as your source file.
▶️ Run
./main

🧰 Dependencies
Library	Purpose
<X11/Xlib.h>	Core X11 graphics and input
<X11/Xft/Xft.h>	Anti-aliased font rendering
<sys/wait.h>, <unistd.h>	Process management
<regex>, <sstream>, <fstream>	Command parsing and I/O
<omp.h>	Parallel processing support
<poll.h>	I/O multiplexing for multiWatch


🧯 Signal Handling
SIGINT → Caught by custom handler, safely interrupts running commands.
SIGTSTP → Sends running command to background.
SIGTERM → Used for cleanup when closing tabs or stopping multiWatch.

🧑‍💻 Author

Developed by: Parth Upadhyay (25CS60R35)
Language: C++17
Platform: Linux (X11-based systems)