#ifndef TERMINAL_H
#define TERMINAL_H

//Header files
#include "helper_fun.h"
#include "variables.h"
#include <X11/Xft/Xft.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale.h>
#include <map>
#include <omp.h>
#include <regex>
#include <signal.h>
#include <sstream>
#include <string>
#include <sys/poll.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

class Terminal {
private:
  // variables needed
  Display *display;
  Window window;
  int sc;
  int width;
  int height;
  int CHAR_HEIGHT;
  XftFont *font;
  XftDraw *draw;
  XftColor textColor;
  XftColor bgColor;
  std::vector<TerminalTab> tabs;
  std::vector<Job> background_jobs;
  std::vector<pid_t> pids;
  int active_tab_index = 0;
  const char *prompt = u8"user@myterm> ";
  const char *search_prompt = u8"Enter Search prompt : ";
  bool running = true;
  const char *continuation_prompt = u8"> ";
  Button addButton = {10, 10, 40, 30, "+"};
  Button removeButton = {60, 10, 40, 30, "<"};
  Button crossButton = {110, 10, 40, 30, "X"};
  static volatile sig_atomic_t mw_stop_flag;
  static void mw_sigint_handler(int) { mw_stop_flag = 1; }
  static Terminal *active_instance;
  static void sigint_handler(int signo) {
    if (active_instance) {
      active_instance->handleCtrlC();
    }
  }

public:
  Terminal() {
    active_instance = this;
    // Signal Handler
    struct sigaction sa;
    sa.sa_handler = Terminal::sigint_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART; 
    sigaction(SIGINT, &sa, nullptr);

    // UTF-8 COMPAITABLE
    setlocale(LC_ALL, "en_US.UTF-8");
    
    // UI START
    display = XOpenDisplay(nullptr);
    if (!display) {
      fprintf(stderr, "Error opening display.\n");
      return;
    }
    Screen *scrn = DefaultScreenOfDisplay(display);
    sc = DefaultScreen(display);
    width = scrn->width;
    height = scrn->height;
    window = XCreateSimpleWindow(
        display, DefaultRootWindow(display), width / 4, height / 3, width / 2,
        height / 2, 2, BlackPixel(display, sc), WhitePixel(display, sc));
    XMapWindow(display, window);
    XTextProperty windowName;
    // Name our window MY term
    const char *name = u8"MyTerm";
    XStringListToTextProperty(const_cast<char **>(&name), 1, &windowName);
    XSetWMName(display, window, &windowName);
    // Enable this interrupts
    XSelectInput(display, window,
                 KeyPressMask | ExposureMask | ButtonPressMask);
    draw = XftDrawCreate(display, window, DefaultVisual(display, sc),
                         DefaultColormap(display, sc));
    font = XftFontOpenName(display, sc, "monospace-12");
    if (!font) {
      fprintf(stderr, "Fatal: Could not load font.\n");
      running = false;
      return;
    }
    XftColorAllocName(display, DefaultVisual(display, sc),
                      DefaultColormap(display, sc), "#FFFFFF", &textColor);
    XftColorAllocName(display, DefaultVisual(display, sc),
                      DefaultColormap(display, sc), "#290D07", &bgColor);
    CHAR_HEIGHT = font->ascent + font->descent;
    openTab();
  }

  ~Terminal() {
    // destroy current tab
    if (display) {
      if (draw)
        XftDrawDestroy(draw);
      if (font)
        XftFontClose(display, font);
      XCloseDisplay(display);
    }
  }

  void run() {
    // Run our tab
    while (running) {
      if (tabs.empty())
        break;
      TerminalTab &tab = tabs[active_tab_index];
      bool needs_redraw = processUserInput(tab);
      if (needs_redraw) {
        renderDisplay();
      }
      usleep(10000);
    }
  }

private:
  bool processUserInput(TerminalTab &tab) {
    bool needs_redraw = false;
    while (XPending(display)) {
      XEvent event;
      XNextEvent(display, &event);
      // handle ip in form of expose event key event or button event 
      if (event.type == Expose) {
        needs_redraw = true;
      } else if (event.type == KeyPress) {
        needs_redraw = handleKeyInput(event.xkey, tab);
      } else if (event.type == ButtonPress) {
        handleButtonInput(event.xbutton);
        needs_redraw = true;
      }
    }
    return needs_redraw;
  }

  void handleCtrlC() {
    // Clear current input
    if (tabs.empty())
      return;
    // clear ips to display
    TerminalTab &tab = tabs[active_tab_index];
    tab.multiline_buffer.clear();
    tab.input_line.clear();
    tab.issearching = false;
    tab.search_query.clear();
    tab.display_buffer.push_back("^C");
    tab.cursor_pos = 0;
    // kill all active pids
    for (pid_t pid : pids) {
      if (pid > 0)
        kill(pid, SIGTERM);
    }
    pids.clear();
    mw_stop_flag = 1;
    renderDisplay();
  }

  void handleCtrlZ(TerminalTab &tab) {
    // clear ip and diplay sent to bg
    tab.display_buffer.push_back("^Z (sent to background)");
    tab.input_line.clear();
    tab.multiline_buffer.clear();
    tab.cursor_pos = 0;

    // sent all process to halt
    if (!pids.empty()) {
      for (pid_t pid : pids) {
        if (pid > 0) {
          kill(pid, SIGTSTP);
          background_jobs.push_back({pid, tab.input_line, false});
        }
      }
      mw_stop_flag = 1;
      renderDisplay();

    pids.clear();
    }
  }

  void searchHistory(TerminalTab &tab) {
    int sz = tab.history.size() - 10000;
    if (sz < 0)
      sz = 0;
    // find all last 10000 cmds
    for (int i = tab.history.size() - 1; i >= sz; i--) {
      std::string n_cmd = tab.history[i];
      if (n_cmd.find(tab.search_query) != std::string::npos) {

        tab.display_buffer.push_back(n_cmd);
        return;
      }
    }

    std::string longest = "";
    std::string ans = "";
    // check for one then LCS  > 2
    for (int i = tab.history.size() - 1; i >= sz; i--) {
      std::string n_cmd = tab.history[i];
      std::string newStr = longestCommonSubstring(n_cmd, tab.search_query);
      if (newStr.size() > longest.size()) {
        longest = newStr;
        ans = n_cmd;
      }
    }
    if (longest.size() > 2) {
      tab.display_buffer.push_back(ans);
      return;
    }
    //  No match
    tab.display_buffer.push_back("No match for search term in history.");
  }
  // auto complete
  std::string find_file_interactive(TerminalTab &tab,
                                    const std::string &inpFile) {
    int pos = strip(inpFile);
    // find prefix of file
    std::string prefix = inpFile.substr(pos + 1);
    std::vector<std::string> filenames;
    // all files in current directory
    DIR *dir = opendir(".");
    if (dir) {
      struct dirent *entry;
      while ((entry = readdir(dir)) != nullptr) {
        std::string fname = entry->d_name;
        if (fname != "." && fname != ".." && fname.rfind(prefix, 0) == 0)
          filenames.push_back(fname);
      }
      closedir(dir);
    }

    if (filenames.empty())
      return inpFile;
    std::string lcp = filenames[0];
    for (const auto &f : filenames) {
      size_t i = 0;
      while (i < lcp.size() && i < f.size() && lcp[i] == f[i])
        i++;
      lcp = lcp.substr(0, i);
    }
    // if files are multiple show choices
    if (filenames.size() > 1 ) { 
      tab.display_buffer.push_back("Multiple matches found:");
      for (size_t i = 0; i < filenames.size(); i++) {
        tab.display_buffer.push_back(std::to_string(i + 1) + ": " +
                                     filenames[i]);
      }
      tab.display_buffer.push_back(
          "Choose a file by number or continue typing:");

      renderDisplay();
      std::string choice;
      tab.input_line.clear();
      tab.cursor_pos = 0;
      bool waiting = true;
      // enter choice for option
      while (waiting) {
        if (XPending(display)) {
          XEvent event;
          XNextEvent(display, &event);
          if (event.type == KeyPress) {
            char buffer[64];
            KeySym keySym;
            int len = XLookupString(&event.xkey, buffer, sizeof(buffer),
                                    &keySym, nullptr);
            if (keySym == XK_Return) {
              waiting = false;
              break;
            } else if (keySym == XK_BackSpace && !choice.empty()) {
              choice.pop_back();
              tab.input_line = choice;
              tab.cursor_pos = choice.length();
              renderDisplay();
            } else if (len > 0) {
              choice.append(buffer, len);
              tab.input_line = choice;
              tab.cursor_pos = choice.length();
              renderDisplay();
            }
          }
        }
        usleep(10000);
      }

      // return choice
      if (!choice.empty()) {
        int index = std::stoi(choice) - 1;
        if (index >= 0 && (size_t)index < filenames.size())
          return inpFile.substr(0, pos + 1) + filenames[index];
      }
    }
    // return op
    return inpFile.substr(0, pos + 1) + lcp;
  }

  // execute multiline commands
  void executeMultilineCommand(TerminalTab &tab) {
    // break ip line into parts and preprocess lines
    std::istringstream iss(tab.multiline_buffer);
    std::string line;
    line = tab.multiline_buffer;
    if (line.empty()) {
      tab.multiline_buffer.clear();
      tab.input_line.clear();
      tab.in_multiline_input = false;
      scroll_pos = tab.display_buffer.size();
      return;
    }
    // push commands into history
    tab.history.push_back(line);
    line = std::regex_replace(line, std::regex(R"(\s+$)"), "");
    // process cd
    if (line.substr(0, 3) == "cd ") {
      std::string path = line.substr(3);
      path.erase(0, path.find_first_not_of(" \t"));
      
      if (path.empty())
        path = getenv("HOME") ? getenv("HOME") : "/";
      if (chdir(path.c_str()) != 0)
        tab.display_buffer.push_back("cd: no such file or directory: " + path);
    } else if (line.find('|') != std::string::npos) {
      std::vector<std::string> commands = splitByPipe(line);
      std::string output = executePipedCommands(commands);
      std::istringstream out_stream(output);
      std::string out_line;
      // display piped commands final op
      while (std::getline(out_stream, out_line))
        tab.display_buffer.push_back(out_line);
    } else if (line.find('<') != std::string::npos ||
               line.find('>') != std::string::npos ||
               line.find("multiWatch") != std::string::npos) {
      // Handle ip op file redirections
      executeWithRedirection(line, tab);
    } else {
      // search history
      if (line == "history") {
        int sz = tab.history.size() - 10000;
        if (sz < 0)
          sz = 0;
        for (int i = tab.history.size() - 1; i >= sz; i--) {
          std::string n_cmd = tab.history[i];
          tab.display_buffer.push_back(n_cmd);
        }
      } else {
      // execute command
        std::string output = executeCommand(line);
        std::istringstream out_stream(output);
        // display op
        std::string out_line;
        while (std::getline(out_stream, out_line))
          tab.display_buffer.push_back(out_line);
      }
      // }
    }
    // once all commands processed clear ip buffers
    tab.multiline_buffer.clear();
    tab.input_line.clear();
    tab.in_multiline_input = false;
    scroll_pos = tab.display_buffer.size();
  }
  bool handleKeyInput(XKeyEvent &xkey, TerminalTab &tab) {
    char buffer[64];
    KeySym keySym;
    int len = XLookupString(&xkey, buffer, sizeof(buffer), &keySym, nullptr);
    // ctrl + c for termination
    if ((xkey.state & ControlMask) && (keySym == XK_c || keySym == XK_C)) {
      handleCtrlC();
      return true;
    } else if ((xkey.state & ControlMask) &&
               (keySym == XK_a || keySym == XK_A)) {
      //Ctrl + a to put pointer at start 
      tab.cursor_pos = 0;
      return true;
    } else if ((xkey.state & ControlMask) &&
               (keySym == XK_E || keySym == XK_e)) {
      // Ctrl + e for pointer at last 
      tab.cursor_pos = tab.input_line.length();
      return true;
    } else if (keySym == XK_Tab) {
      // tab for auto complete
      size_t pos = tab.input_line.rfind(' ');
      if (pos < 0)
        pos = 0;
      std::string str = tab.input_line;
      tab.input_line.clear();
      tab.input_line = str.substr(0, pos + 1) +
                       find_file_interactive(tab, str.substr(pos + 1));
      tab.cursor_pos = tab.input_line.length();
      return true;
    } else if (keySym == XK_Left) {
      // move left 
      tab.cursor_pos = prev_char_offset(tab.input_line, tab.cursor_pos);
      return true;
    } else if (keySym == XK_Right) {
      // pointer to right
      tab.cursor_pos = next_char_offset(tab.input_line, tab.cursor_pos);
      return true;
    } else if ((xkey.state & ControlMask) &&
               (keySym == XK_z || keySym == XK_Z)) {
      // pause commands
      handleCtrlZ(tab);
      return true;
    } else if ((xkey.state & ControlMask) &&
               (keySym == XK_r || keySym == XK_R)) {
      // open search menu
        if (!tab.issearching) {
        tab.issearching = true;
        tab.search_query.clear();
        tab.input_line.clear();
      }
      return true;
    } else if (tab.issearching) {
      // ip in search mode
      if (keySym == XK_Return) {
        // return searched 
        std::string full_line = search_prompt + tab.search_query;
        tab.display_buffer.push_back(full_line);
        searchHistory(tab);
        tab.issearching = false;
        // end search
      } else if (keySym == XK_Escape) {
        tab.input_line.clear();
        tab.issearching = false;
      } else if (keySym == XK_BackSpace) {
        // edit ip in search
        if (tab.search_query.length() > 0) {
          size_t prev_pos =
              prev_char_offset(tab.search_query, tab.search_query.length());
          tab.search_query.erase(prev_pos);
        }
      } else if (len > 0) {
        // append buffer 
        tab.search_query.append(buffer, len);
      }
      return true;
    } else if (keySym == XK_Escape) {
      // end tabb
      running = false;
      return false;
    } else if (keySym == XK_BackSpace) {
      // pop last in input
      if (tab.cursor_pos > 0) {
        size_t prev_pos = prev_char_offset(tab.input_line, tab.cursor_pos);
        tab.input_line.erase(prev_pos, tab.cursor_pos - prev_pos);
        tab.cursor_pos = prev_pos;
      }
      return true;
    } else if (keySym == XK_Return) {
      // go into search
      tab.cursor_pos = 0;
      tab.multiline_buffer += tab.input_line;
      const char *current_prompt =
          tab.in_multiline_input ? continuation_prompt : prompt;
      tab.display_buffer.push_back(std::string(current_prompt) +
                                   tab.input_line);
      bool should_continue = false;

      if (tab.input_line.size() >= 1) {
        // check for last / to enter multiline ip
        std::string lastthree =
            tab.input_line.substr(tab.input_line.size() - 1, 1);
        if (lastthree == "\\") {
          // get to next line
          tab.multiline_buffer.pop_back();
          tab.input_line.clear();
          tab.in_multiline_input = true;
          should_continue = true;
          scroll_pos = tab.display_buffer.size();
        }
      }
      // execute multiline command
      if (!should_continue) {
        executeMultilineCommand(tab);
      }
      tab.issearching = false;
      return true;
    } else if (len > 0) {
      // insert into command the text
      tab.input_line.insert(tab.cursor_pos, buffer, len);
      tab.cursor_pos += len;
      return true;
    }
    return false;
  }
  // execute linear commands
  std::string executeCommand(const std::string &cmd) {
    int pipefd[2];
    // create pipe
    if (pipe(pipefd) == -1) {
      perror("pipe failed");
      return "";
    }
    // fork process
    pid_t pid = fork();
    if (pid < 0) {
      perror("fork failed");
      return "";
    }
    // dup to create copy of file descriptor
    if (pid == 0) {
      close(pipefd[0]);
      dup2(pipefd[1], STDOUT_FILENO);
      dup2(pipefd[1], STDERR_FILENO);
      close(pipefd[1]);
      std::istringstream iss(cmd);
      std::vector<std::string> tokens;
      std::string tok;
      // push commands tokens intp it
      while (iss >> tok) {
        tokens.push_back(tok);
      }
      if (tokens.empty())
        _exit(1);
      std::vector<char *> argv;
      for (auto &t : tokens)
        argv.push_back(const_cast<char *>(t.c_str()));
      argv.push_back(nullptr);
      // execute commands 
      execvp(argv[0], argv.data());
      perror("execvp failed");
      _exit(1);
    } else {
      pids.push_back(pid);
      close(pipefd[1]);
      char buffer[4096];
      ssize_t bytesRead;
      std::string output;
      // read op from pipes
      while ((bytesRead = read(pipefd[0], buffer, sizeof(buffer) - 1)) > 0) {
        buffer[bytesRead] = '\0';
        output += buffer;
      }
      close(pipefd[0]);
      // wait for pid to close
      waitpid(pid, nullptr, 0);
      pids.erase(std::remove(pids.begin(), pids.end(), pid), pids.end());
      return output;
    }
  }
  std::string executePipedCommands(const std::vector<std::string> &commands) {
    if (commands.empty())
      return "";
    // total number of piped command
    int num_commands = commands.size();
    std::vector<int> fds(2 * (num_commands - 1));
    for (int i = 0; i < num_commands - 1; ++i) {
      // create 2*n pipes command 
      if (pipe(fds.data() + i * 2) < 0) {
        perror("pipe failed");
        return "";
      }
    }
    // output pipe for each 
    int out_pipe[2];
    if (pipe(out_pipe) < 0) {
      perror("output pipe failed");
      return "";
    }
    // local pids for the current pipe
    std::vector<pid_t> local_pids;
    // run for n-1 process
    for (int i = 0; i < num_commands; ++i) {
      pid_t pid = fork();
      // fork and write in Stdin file for each
      if (pid == 0) {
        if (i > 0) {
          dup2(fds[(i - 1) * 2], STDIN_FILENO);
        }
        // for n-1 execute file descriptor
        if (i < num_commands - 1) {
          dup2(fds[i * 2 + 1], STDOUT_FILENO);
        } else {
          // for nth pipe exxecute and write in op pipe
          dup2(out_pipe[1], STDOUT_FILENO);
        }
        // close all pipes
        for (size_t j = 0; j < fds.size(); ++j) {
          close(fds[j]);
        }
        // close op pipes
        close(out_pipe[0]);
        close(out_pipe[1]);
        std::istringstream iss(commands[i]);
        std::vector<std::string> tokens;
        std::string tok;
        // get final command
        while (iss >> tok) {
          tokens.push_back(tok);
        }
        if (tokens.empty())
          _exit(1);

        std::vector<char *> argv;
        for (auto &t : tokens)
          argv.push_back(const_cast<char *>(t.c_str()));
        argv.push_back(nullptr);
        // execute pipes commands
        execvp(argv[0], argv.data());
        perror("execvp failed in pipe");
        _exit(1);
      } else if (pid < 0) {
        perror("fork failed");
        return "";
      } else {
        // push pids in pipes
        pids.push_back(pid);
        local_pids.push_back(pid);
      }
    }

    for (size_t i = 0; i < fds.size(); ++i) {
      close(fds[i]);
    }
    close(out_pipe[1]);
    std::string output;
    char buffer[4096];
    ssize_t bytesRead;
    // write op in pipes
    while ((bytesRead = read(out_pipe[0], buffer, sizeof(buffer) - 1)) > 0) {
      buffer[bytesRead] = '\0';
      output += buffer;
    }
    close(out_pipe[0]);
    // erase all piped command
    for (pid_t pid : local_pids) {
      waitpid(pid, nullptr, 0);
      pids.erase(std::remove(pids.begin(), pids.end(), pid), pids.end());
    }

    return output;
  }

  // execute multiwatch
  void executeMultiWatch(const std::vector<std::string> &commands,
                         TerminalTab &tab) {
    mw_stop_flag = 0;
    // signal to end loop
    struct sigaction act, oldact;
    memset(&act, 0, sizeof(act));
    act.sa_handler = mw_sigint_handler;
    sigemptyset(&act.sa_mask);
    sigaction(SIGINT, &act, &oldact);

    // get all childrems 
    std::vector<ChildInfo> children;

    auto spawn_child = [&](const std::string &cmd) -> ChildInfo {
      pid_t pid = fork();
      if (pid < 0) {
        tab.display_buffer.push_back("multiWatch: fork failed for " + cmd);
        return {};
      }

      // store file in .temp
      if (pid == 0) {
        std::string temp_file = ".temp." + std::to_string(getpid()) + ".txt";
        setvbuf(stdout, nullptr, _IONBF, 0);
        setvbuf(stderr, nullptr, _IONBF, 0);
        // open and write in file
        FILE *fp = freopen(temp_file.c_str(), "w", stdout);
        if (!fp)
          perror("freopen stdout failed");
        fp = freopen(temp_file.c_str(), "w", stderr);
        if (!fp)
          perror("freopen stderr failed");
        fflush(stdout);
        fflush(stderr);

        // store commands in vector
        std::istringstream iss(cmd);
        std::vector<std::string> args;
        std::string tok;
        while (iss >> tok)
          args.push_back(tok);
        if (args.empty())
          _exit(1);

          // push commands in vector
        std::vector<char *> argv;
        for (auto &s : args)
          argv.push_back(const_cast<char *>(s.c_str()));
        argv.push_back(nullptr);

        // execute commands 
        execvp(argv[0], argv.data());
        perror("execvp failed");
        _exit(1);
      }
      pids.push_back(pid);

      // read commands
      std::string temp_file = ".temp." + std::to_string(pid) + ".txt";

      int fd = -1;
      for (int i = 0; i < 50 && fd < 0; ++i) {
        fd = open(temp_file.c_str(), O_RDONLY | O_NONBLOCK);
        if (fd < 0)
          usleep(100000);
      }

      if (fd < 0) {
        tab.display_buffer.push_back(
            "multiWatch: failed to open temp file for " + cmd);
      }

      return {pid, cmd, temp_file, fd, ""};
    };
    for (auto &cmd : commands) {
      if (mw_stop_flag)
        break;
      ChildInfo c = spawn_child(cmd);
      if (c.fd >= 0)
        children.push_back(c);
    }
    // poll commands to get file ready for op
    while (!mw_stop_flag && !children.empty()) {
      std::vector<struct pollfd> pfds;
      for (auto &c : children) {
        struct pollfd pfd;
        pfd.fd = c.fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        pfds.push_back(pfd);
      }

      int ret = poll(pfds.data(), pfds.size(), 100);
      if (ret > 0) {
        //  ren all commands ready 
        for (size_t i = 0; i < children.size(); ++i) {
          auto &c = children[i];
          if (pfds[i].revents & POLLIN) {
            char buf[4096];
            ssize_t n = read(c.fd, buf, sizeof(buf));
            if (n > 0) {
              c.leftover += std::string(buf, n);
              size_t pos;
              tab.display_buffer.push_back("\"" + c.cmd + "\" , " +
                                           timestamp() + " : ");
              while ((pos = c.leftover.find('\n')) != std::string::npos) {
                std::string line = c.leftover.substr(0, pos);
                c.leftover.erase(0, pos + 1);
                tab.display_buffer.push_back(line);
                renderDisplay();
              }
            }
          }
        }
      }

      // remove command i.e completed 
      for (auto it = children.begin(); it != children.end();) {
        int status;
        pid_t w = waitpid(it->pid, &status, WNOHANG);
        if (w > 0) {
          pids.erase(std::remove(pids.begin(), pids.end(), it->pid),
                     pids.end());
          if (!it->leftover.empty()) {
            tab.display_buffer.push_back("\"" + it->cmd + "\" , " +
                                         timestamp() + " : " + it->leftover);
            renderDisplay();
            it->leftover.clear();
          }

          close(it->fd);
          unlink(it->temp_file.c_str());

          if (!mw_stop_flag) {
            *it = spawn_child(it->cmd);
            ++it;
          } else {
            it = children.erase(it);
          }
        } else {
          ++it;
        }
      }
    }
    
    // kill all completed commands
    for (auto &c : children) {
      kill(c.pid, SIGTERM);
      pids.erase(std::remove(pids.begin(), pids.end(), c.pid), pids.end());
      close(c.fd);
      unlink(c.temp_file.c_str());
      int status;
      waitpid(c.pid, &status, 0);
    }

    tab.display_buffer.push_back("^C (multiWatch interrupted)");
    renderDisplay(); // Final redraw
    sigaction(SIGINT, &oldact, nullptr);
  }

  // execute commands with redirection files
  void executeWithRedirection(const std::string &cmd, TerminalTab &tab) {
    std::string program = "";
    std::vector<std::string> input_files;
    std::string outfile;
    // get files < as prefix
    std::regex infile_regex(R"(<\s*([^\s>]+))");
    // get files > as prefix
    std::regex outfile_regex(R"(>\s*([^\s<]+))");
    // match files with < or >
    std::smatch out_match;
    if (std::regex_search(cmd, out_match, outfile_regex)) {
      outfile = out_match[1];
    }
    for (std::sregex_iterator it(cmd.begin(), cmd.end(), infile_regex);
         it != std::sregex_iterator(); ++it) {
      input_files.push_back((*it)[1]);
    }


    program += std::regex_replace(cmd, infile_regex, "");
    program = std::regex_replace(program, outfile_regex, "");
    program = std::regex_replace(program, std::regex(R"(\s+$)"), "");
    if (program.empty()) {
      return;
    }
    
    for (auto it : input_files)
      program = program + " " + it;
    
      // run multiwatch
      if (program.find("multiWatch") != std::string::npos) {
      size_t start = program.find('[');
      size_t end = program.find(']');
      if (start == std::string::npos || end == std::string::npos ||
          end <= start) {
        tab.display_buffer.push_back(
            "multiWatch: invalid syntax. Use: multiWatch [\"cmd1\",\"cmd2\"]");
        return;
      }

      // get from [ to ] both exclusive
      std::string inside = program.substr(start + 1, end - start - 1);
      std::vector<std::string> commands;
      std::stringstream ss(inside);
      std::string part;
      // run all commands
      while (std::getline(ss, part, ',')) {
        size_t a = part.find_first_not_of(" \t\n\r");
        size_t b = part.find_last_not_of(" \t\n\r");
        if (a == std::string::npos)
          continue;
        std::string token = part.substr(a, b - a + 1);
        if (token.size() >= 2 &&
            ((token.front() == '"' && token.back() == '"') ||
             (token.front() == '\'' && token.back() == '\'')))
          token = token.substr(1, token.size() - 2);
        commands.push_back(token);
      }
      // execute multiwatch
      executeMultiWatch(commands, tab);
      return;

    } else {
      // run if not present
      program = executeCommand(program);
      if (outfile.empty()) {
        std::istringstream iss(program);
        std::string line;
        while (std::getline(iss, line)) {
          tab.display_buffer.push_back(line);
        }
        return;
      }
      std::ofstream ofile(outfile);
      if (!ofile) {
        return;
      }
      ofile << program;
      ofile.close();
    }
  }

  void handleButtonInput(XButtonEvent &btn) {
    // create new tab
    if (btn.x >= addButton.x && btn.x <= addButton.x + addButton.w &&
        btn.y >= addButton.y && btn.y <= addButton.y + addButton.h) {
      openTab();
    } else if (btn.x >= crossButton.x &&
               btn.x <= crossButton.x + crossButton.w &&
               btn.y >= crossButton.y &&
               btn.y <= crossButton.y + crossButton.h) {
        // close tabs
        if (!tabs.empty()) {
        tabs.erase(tabs.begin() + active_tab_index);
        if (active_tab_index >= (int)tabs.size())
          active_tab_index = tabs.size() - 1;
      } else {
        running = false;
      }
    } else if (btn.x >= removeButton.x &&
               btn.x <= removeButton.x + removeButton.w &&
               btn.y >= removeButton.y &&
               btn.y <= removeButton.y + removeButton.h) {
    //  next tab
        if (!tabs.empty())
        active_tab_index = (active_tab_index + tabs.size() - 1) % tabs.size();
    }
  }

  // redraw display
  void renderDisplay() {
    XftDrawRect(draw, &bgColor, 0, 0, width, height);
    renderButtons();
    renderTabNo();
    renderTerminalContent();
    drawScrollbar();
    XFlush(display);
  }

  // redraw buttons
  void renderButtons() {
    drawButton(addButton);
    drawButton(removeButton);
    drawButton(crossButton);
  }

  // redraw heading
  void renderTabNo() {
    std::string text = "Tab No " + std::to_string(active_tab_index + 1);
    XftDrawStringUtf8(draw, &textColor, font, crossButton.x + 50,
                      crossButton.y + 22, (const FcChar8 *)text.c_str(),
                      text.size());
  }
  // redraw terminal content
  void renderTerminalContent() {
    if (tabs.empty())
      return;

    TerminalTab &tab = tabs[active_tab_index];
    int x_margin = 5;
    int y_start = addButton.y + addButton.h + 20;

    XWindowAttributes attrs;
    XGetWindowAttributes(display, window, &attrs);
    width = attrs.width;
    height = attrs.height;

    int available_height = height - y_start;
    int max_lines = available_height / CHAR_HEIGHT - 1;
    if (max_lines < 1)
      max_lines = 1;

      // commands
    std::vector<std::string> flat = flattenDisplayBuffer(tab.display_buffer);
    int total_lines = flat.size();
    if (total_lines <= 0)
      total_lines = 1;
    if (scroll_pos < 0)
      scroll_pos = 0;
    if ((size_t)scroll_pos > flat.size())
      scroll_pos = flat.size();

    size_t start_line = scroll_pos;
    if (start_line + (size_t)max_lines > flat.size()) {
      start_line =
          flat.size() > (size_t)max_lines ? flat.size() - max_lines : 0;
    }

    // get all ops
    int y = y_start;
    for (size_t i = start_line;
         i < flat.size() && (int)(i - start_line) < max_lines; ++i) {
      const std::string &line = flat[i];
      XftDrawStringUtf8(draw, &textColor, font, x_margin, y + font->ascent,
                        (const FcChar8 *)line.c_str(), line.size());
      y += CHAR_HEIGHT;
    }
    std::string full_line;
    int cursorX;

    // currently in search mode
    if (tab.issearching) {
      full_line = search_prompt + tab.search_query;
      XftDrawStringUtf8(draw, &textColor, font, x_margin, y + font->ascent,
                        (const FcChar8 *)full_line.c_str(), full_line.size());

      XGlyphInfo extents;
      XftTextExtentsUtf8(display, font, (const FcChar8 *)full_line.c_str(),
                         full_line.length(), &extents);
      cursorX = x_margin + extents.xOff;
    } else {
      // current promts to be displayed in display
      const char *current_prompt =
          tab.in_multiline_input ? continuation_prompt : prompt;
      full_line = std::string(current_prompt) + tab.input_line;
      XftDrawStringUtf8(draw, &textColor, font, x_margin, y + font->ascent,
                        (const FcChar8 *)full_line.c_str(), full_line.size());
      // text before cursor
      std::string text_before_cursor = std::string(current_prompt) +
                                       tab.input_line.substr(0, tab.cursor_pos);
      XGlyphInfo extents;
      XftTextExtentsUtf8(display, font,
                         (const FcChar8 *)text_before_cursor.c_str(),
                         text_before_cursor.length(), &extents);
      cursorX = x_margin + extents.xOff;
    }
    XftDrawRect(draw, &textColor, cursorX, y, 2, CHAR_HEIGHT);
  }

  // draw buttons to be displayed in op
  void drawButton(const Button &btn) {
    GC gc = XCreateGC(display, window, 0, nullptr);
    XSetForeground(display, gc, WhitePixel(display, sc));
    XDrawRectangle(display, window, gc, btn.x, btn.y, btn.w, btn.h);
    XGlyphInfo extents;
    XftTextExtentsUtf8(display, font, (const FcChar8 *)btn.label.c_str(),
                       btn.label.size(), &extents);
    int textX = btn.x + (btn.w - extents.width) / 2;
    int textY = btn.y + (btn.h + font->ascent - font->descent) / 2;

    XftDrawStringUtf8(draw, &textColor, font, textX, textY,
                      (const FcChar8 *)btn.label.c_str(), btn.label.size());

    XFreeGC(display, gc);
  }

  // draw scrollbar to ops
  void drawScrollbar() {
    if (tabs.empty())
      return;

    TerminalTab &tab = tabs[active_tab_index];
    GC gc = XCreateGC(display, window, 0, nullptr);

    int y_start = addButton.y + addButton.h + 20;
    int available_height = height - y_start;

    int total_lines = tab.display_buffer.size();
    if (total_lines <= 0)
      total_lines = 1;

    int visible_lines = available_height / CHAR_HEIGHT;
    if (visible_lines <= 0)
      visible_lines = 1;
    if (visible_lines >= total_lines)
      return;

    XSetForeground(display, gc, WhitePixel(display, sc));
    XFillRectangle(display, window, gc, width - scroll_width, y_start,
                   scroll_width, available_height);

    int thumb_height =
        std::max(20, (visible_lines * available_height) / total_lines);
    int thumb_y = y_start + (scroll_pos * available_height) / total_lines;

    XSetForeground(display, gc, BlackPixel(display, sc));
    XFillRectangle(display, window, gc, width - scroll_width, thumb_y,
                   scroll_width, thumb_height);

    XFreeGC(display, gc);
  }

  // open tabs 
  void openTab() {
    TerminalTab newTab(tabs.size());
    tabs.push_back(newTab);
    active_tab_index = tabs.size() - 1;
  }
};
volatile sig_atomic_t Terminal::mw_stop_flag = 0;
Terminal *Terminal::active_instance = nullptr;

#endif