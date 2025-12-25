#ifndef VARIABLES_H
#define VARIABLES_H

#include <string>
#include <unistd.h>
#include <vector>

// Button structure its topmost x,y,width ,height ,label
struct Button {
  int x, y, w, h;
  std::string label;
};
// positon of scrollBar
int scroll_pos = 0;
int scroll_width = 15;
int active_tab_index = 0;

// structure of terminal tabs
struct TerminalTab {
  int id;          // identifier for this terminal tab
  pid_t child_pid; // Process that is running id
  pid_t pid;

  bool busy = false;                       // if a programn is being runned
  std::vector<std::string> display_buffer; // what still needs to be desplayer
  std::vector<std::string> history; // hiostory of command already executed
  std::string input_line;           // input given
  std::string leftover;             // output awiiting completion
  int currx, curry;                 // position where we need to write currently
  std::string search_query;         // querry that needs to be searched
  bool issearching;                 // if run command is in execution
  std::string multiline_buffer;     // buffer for storing multi-line user input
  bool in_multiline_input = false;  // if multilinr input is given
  int cursor_pos = 0;               // posiion of cursor within i/p
  std::vector<pid_t> multiwatch_pids;  
  std::string currect_history = ""; // historu currrntly recalled
  TerminalTab(int tab_id) : id(tab_id), child_pid(-1), currx(0), curry(0) {
    issearching = false;
  }
};

struct ChildInfo {
  pid_t pid;//process Id pf children
  std::string cmd;// commnad to be run
  std::string temp_file;//finlelocation
  int fd;//file descriptor
  std::string leftover;//leftover string to be runned
};
struct Job {
  pid_t pid;
  std::string command;
  bool running; // true if still running
};

#endif