/********************************************************************************\
**                                                                              **
**  Copyright (C) 2008 Josh Ventura                                             **
**                                                                              **
**  This file is a part of the ENIGMA Development environment.                  **
**                                                                              **
**                                                                              **
**  ENIGMA is free software: you can redistribute it and/or modify it under the **
**  terms of the GNU General Public License as published by the Free Software   **
**  Foundation, version 3 of the license or any later version.                  **
**                                                                              **
**  This application and its source code is distributed AS-IS, WITHOUT ANY      **
**  WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS   **
**  FOR A PARTICULAR PURPOSE. See the GNU General Public License for more       **
**  details.                                                                    **
**                                                                              **
**  You should have recieved a copy of the GNU General Public License along     **
**  with this code. If not, see <http://www.gnu.org/licenses/>                  **
**                                                                              **
**  ENIGMA is an environment designed to create games and other programs with a **
**  high-level, fully compilable language. Developers of ENIGMA or anything     **
**  associated with ENIGMA are in no way responsible for its users or           **
**  applications created by its users, or damages caused by theCenvironment     **
**  or programs made in the environment.                                        **
**                                                                              **
\********************************************************************************/

#include <string>
#include <climits>
#include <cstdlib>
#include <cerrno>
#include <new>
#include <cstring>
#include <iostream>
#include <vector>
#include <algorithm>

#include "bettersystem.h"
#include "OS_Switchboard.h"
#include "general/parse_basics_old.h"
#include "frontend.h"

#if CURRENT_PLATFORM_ID == OS_FREEBSD || CURRENT_PLATFORM_ID == OS_DRAGONFLY
    #include <sys/user.h>
    #include <libutil.h>
    #if CURRENT_PLATFORM_ID == OS_DRAGONFLY
        #include <sys/param.h>
        #include <sys/sysctl.h>
        #include <kvm.h>
    #endif
#endif

using std::string;

#if CURRENT_PLATFORM_ID == OS_DRAGONFLY
kvm_t *kd = nullptr;
#endif

inline char* scopy(string& str)
{
  char *np = (char*)malloc(str.length()+1);
  if (!np)
    return nullptr; 
  memcpy(np,str.c_str(),str.length()+1);
  return np;
}
#if CURRENT_PLATFORM_ID == OS_WINDOWS
  // Quoted arguments are unescaped by cutout_block() 
  // before quote_windows_argument() builds the command line. 
#endif
#define cut_beginning_string(x) ((x)+1) 
#define cut_termining_string(x) ((x)-1)

inline string cutout_block(const char* source, pt& pos, bool& qed)
{

  qed = false;
  string ret;

  char quote = '\0';

  while (source[pos])
  {
    const char current = source[pos];

    if (quote == '\0')
    {
      if (is_useless(current))
        break;

      if (current == '"' || current == '\'')
      {
        quote = current;
        qed = true;
        ++pos;
        continue;
      }
    }
    else
    {
      if (current == '\\' && source[pos + 1])
      {
        ret.push_back(source[pos++]);
        ret.push_back(source[pos++]);
        continue;
      }

      if (current == quote)
      {
        quote = '\0';
        ++pos;
        continue;
      }
    }

    ret.push_back(source[pos++]);
  }

  while (is_useless(source[pos])) pos++;

  return ret;
}


void myReplace(std::string& str, const std::string& oldStr, const std::string& newStr)
{
  if (oldStr.empty())
    return;
	
  size_t pos = 0;
  while((pos = str.find(oldStr, pos)) != std::string::npos)
  {
     str.replace(pos, oldStr.length(), newStr);
     pos += newStr.length();
  }
}

#if CURRENT_PLATFORM_ID == OS_WINDOWS
    #define byte __windows_byte_workaround
    #include <windows.h>
    #undef byte

    // Quote argv[0] according to the Windows command-line rules.
    // Executable paths cannot contain a double quote.
    static string quote_windows_argument(const string& argument)
    {
      string result;
      result.reserve(argument.size() + 2);
      result.push_back('"');

      size_t backslashes = 0;
      for (char ch : argument)
      {
        if (ch == '\\')
        {
          ++backslashes;
          continue;
        }

        if (ch == '"')
        {
          result.append(backslashes * 2 + 1, '\\');
          result.push_back('"');
        }
        else
        {          result.append(backslashes, '\\');
          result.push_back(ch);
        }

        backslashes = 0;
      }

      // Backslashes immediately before the closing quote
      // must be doubled.
      result.append(backslashes * 2, '\\');
      result.push_back('"');
      return result;
    }

    int e_exec(const char* fcmd, const char* *Cenviron)
    {
      if (fcmd == nullptr)
        return -1;
      if (!has_balanced_quotes(fcmd))
      {
        std::cerr << "ENIGMA: Unbalanced quotes in command\n";
        return -1;
      }		
      while (is_useless(*fcmd))
        fcmd++;
      if (!*fcmd)
        return 0;

      DWORD result;
      bool qued; pt pos = 0;
      string ename = cutout_block(fcmd, pos, qued);
      if (ename == "")
        return 0;

      string application_name = ename;
      if (application_name.size() >= 2 &&
          ((application_name.front() == '"' &&
            application_name.back() == '"') ||
           (application_name.front() == '\'' &&
            application_name.back() == '\'')))
      {
        application_name =
            application_name.substr(1, application_name.size() - 2);
      }

      string parameters = quote_windows_argument(application_name);
      string redirout, redirerr;

      while (fcmd[pos])
      {
        int redirchr = 0;
        string pcur = cutout_block(fcmd, pos, qued);
        
        if (pcur.empty() && !qued)
          continue;

        if (!pcur.empty() && !redirchr && !qued &&
        (  ((pcur[0] == '>' or pcur.substr(0,2) == "1>") and (redirchr = 1))
        or ((pcur.substr(0,2) == "2>") and (redirchr = 2))
        or ((pcur.substr(0,2) == "&>") and (redirchr = 3))
        ))
        {
          string of = (pcur[0] == '>')?
            pcur.length() == 1? cutout_block(fcmd, pos, qued) : pcur.substr(1):
            pcur.length() == 2? cutout_block(fcmd, pos, qued) : pcur.substr(2);

          // A redirection operator must have a filename.

          if (of.empty()) {
            std::cerr << "ENIGMA: Empty redirection filename\n";
            return -1;
          }

           
          if (redirchr & 1)
            redirout = of;
          if (redirchr & 2)
            redirerr = of;
        }
        else
        {
         parameters += " " + quote_windows_argument(pcur);
        }
      }
    myReplace(redirout, "\"", "");
    myReplace(redirerr, "\"", "");


      STARTUPINFO StartupInfo;
      PROCESS_INFORMATION ProcessInformation;

      ZeroMemory(&StartupInfo, sizeof(StartupInfo));
      StartupInfo.cb = sizeof(StartupInfo);

      ZeroMemory(&ProcessInformation, sizeof(ProcessInformation));

      SECURITY_ATTRIBUTES inheritibility{};
      inheritibility.nLength = sizeof(inheritibility);
      inheritibility.lpSecurityDescriptor = nullptr;
      inheritibility.bInheritHandle = TRUE;

      // Output redirection
      HANDLE handleout = INVALID_HANDLE_VALUE, handleerr = INVALID_HANDLE_VALUE;
      HANDLE conin = INVALID_HANDLE_VALUE;
      HANDLE conout = INVALID_HANDLE_VALUE;
      HANDLE std_handle_copies[3] = {
          INVALID_HANDLE_VALUE,
          INVALID_HANDLE_VALUE,
          INVALID_HANDLE_VALUE
      };

      auto close_redirect_handles = [&]() {
        if (conin != INVALID_HANDLE_VALUE) {
          CloseHandle(conin);
          conin = INVALID_HANDLE_VALUE;
        }
        if (conout != INVALID_HANDLE_VALUE) {
          CloseHandle(conout);
          conout = INVALID_HANDLE_VALUE;
        }
        if (handleerr != INVALID_HANDLE_VALUE &&
            handleerr != handleout) {
          CloseHandle(handleerr);
        }
        handleerr = INVALID_HANDLE_VALUE;
        if (handleout != INVALID_HANDLE_VALUE) {
          CloseHandle(handleout);
          handleout = INVALID_HANDLE_VALUE;
        }
        for (HANDLE& handle : std_handle_copies) {
          if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
          }
        }        
      };
      
      if (redirout != "" or redirerr != "")
      {
        if (redirout != "")
	    {
          handleout = CreateFile(redirout.c_str(), FILE_WRITE_DATA, FILE_SHARE_READ|FILE_SHARE_WRITE, &inheritibility, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
          if (handleout == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            cerr << "ENIGMA: Cannot open stdout redirection file. Error "
                 << error << "\n";
            close_redirect_handles();
            return -1;
          }
        }

        if (redirerr.empty()) {
          handleerr = INVALID_HANDLE_VALUE;
        }
        else if (redirerr == redirout)
          handleerr = handleout;
        else
        {
          handleerr = CreateFile(redirerr.c_str(), FILE_WRITE_DATA, FILE_SHARE_READ|FILE_SHARE_WRITE, &inheritibility, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

          if (handleerr == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            cerr << "ENIGMA: Cannot open stderr redirection file. Error "
                 << error << "\n";
            close_redirect_handles();
            return -1;
          }
        }

        StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        StartupInfo.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        StartupInfo.hStdOutput = handleout != INVALID_HANDLE_VALUE
                                     ? handleout
                                     : GetStdHandle(STD_OUTPUT_HANDLE);
        StartupInfo.hStdError = handleerr != INVALID_HANDLE_VALUE
                                    ? handleerr
                                    : GetStdHandle(STD_ERROR_HANDLE);

        if (!StartupInfo.hStdInput ||
            StartupInfo.hStdInput == INVALID_HANDLE_VALUE)
        {
          conin = CreateFile("CONIN$", GENERIC_READ | GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE,
                             &inheritibility, OPEN_EXISTING, 0, NULL);
          if (conin == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            cerr << "ENIGMA: Cannot open CONIN$. Error "
                 << error << "\n";
            close_redirect_handles();
            return -1;
          }

          StartupInfo.hStdInput = conin;
        }

        if (!StartupInfo.hStdOutput ||
            StartupInfo.hStdOutput == INVALID_HANDLE_VALUE ||
            !StartupInfo.hStdError ||
            StartupInfo.hStdError == INVALID_HANDLE_VALUE)
        {
          conout = CreateFile("CONOUT$", GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE,
                              &inheritibility, OPEN_EXISTING, 0, NULL);
          if (conout == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            cerr << "ENIGMA: Cannot open CONOUT$. Error "
                 << error << "\n";
            close_redirect_handles();
            return -1;
          }
          if (!StartupInfo.hStdOutput ||
              StartupInfo.hStdOutput == INVALID_HANDLE_VALUE)
            StartupInfo.hStdOutput = conout;
          if (!StartupInfo.hStdError ||
              StartupInfo.hStdError == INVALID_HANDLE_VALUE)
            StartupInfo.hStdError = conout;
        }

        HANDLE* standard_handles[] = {
            &StartupInfo.hStdInput,
            &StartupInfo.hStdOutput,
            &StartupInfo.hStdError
        };

        for (size_t i = 0; i < 3; ++i) {
          HANDLE source = *standard_handles[i];

          if (source == handleout ||
              source == handleerr ||
              source == conin ||
              source == conout)
            continue;

          HANDLE duplicate = INVALID_HANDLE_VALUE;
          if (!DuplicateHandle(
                  GetCurrentProcess(), source,
                  GetCurrentProcess(), &duplicate,
                  0, TRUE, DUPLICATE_SAME_ACCESS)) {
            const DWORD error = GetLastError();
            cerr << "ENIGMA: Cannot duplicate standard handle: "
                 << error << "\n";
            close_redirect_handles();
            return -1;
          }

          std_handle_copies[i] = duplicate;
          *standard_handles[i] = duplicate;
        }        
      }

      void* Cenviron_use = NULL;
      string Cenviron_flat;
      if (Cenviron)
      {
        std::vector<string> environment;

        try
        {
          for (const char** i = Cenviron; *i; ++i)
          {
            if (*i == nullptr)
              break;

            const string entry(*i);
            
           if (entry.empty())
            {
              close_redirect_handles();          
           return -1; 
	        }          
            
            const size_t separator =
                entry.find('=', entry[0] == '=' ? 1 : 0);

            if (separator == string::npos || separator == 0)
            {
              close_redirect_handles();           
              return -1;
            }
            environment.push_back(entry);
          }

          // Add the default locale only when the caller
          // has not supplied LC_ALL.
          bool has_lc_all = false;
          for (const string& entry : environment)
          {
            const size_t separator = entry.find('=');
            if (separator != string::npos &&
                separator == 6 &&
                CompareStringOrdinal(
                    entry.data(), 6, "LC_ALL", 6, TRUE) == CSTR_EQUAL)
            {
              has_lc_all = true;
              break;
            }
          }

          if (!has_lc_all)
            environment.emplace_back("LC_ALL=C");

          std::sort(environment.begin(), environment.end(),
              [](const string& lhs, const string& rhs)
              {
                const size_t lhs_end =
                    lhs.find('=', lhs[0] == '=' ? 1 : 0);
                const size_t rhs_end =
                    rhs.find('=', rhs[0] == '=' ? 1 : 0);

                const int result = CompareStringOrdinal(
                    lhs.data(), static_cast<int>(lhs_end),
                    rhs.data(), static_cast<int>(rhs_end), TRUE);

                return result == CSTR_LESS_THAN;
              });

          for (const string& entry : environment)
          {
            Cenviron_flat.append(entry);
            Cenviron_flat.push_back('\0');
          }

          Cenviron_flat.push_back('\0');
        }
        catch (const std::bad_alloc&)
        {
		  close_redirect_handles();
          return -1;
        }

        Cenviron_use = (void*)Cenviron_flat.c_str();
      }

      DWORD creationFlags = CREATE_DEFAULT_ERROR_MODE;
      if (build_enable_stop)
        creationFlags |= CREATE_NEW_PROCESS_GROUP;

      // Handle inheritance is unnecessary when no output
      // redirection handles have been created.
      const BOOL inherit_handles =
          (!redirout.empty() || !redirerr.empty()) ? TRUE : FALSE;
        
      if (CreateProcessA(application_name.c_str(),
                         parameters.empty() ? NULL :
                         &parameters[0],
                         NULL,&inheritibility,inherit_handles,creationFlags,
                         Cenviron_use,NULL,&StartupInfo,&ProcessInformation))
      {
        DWORD timeout = build_enable_stop ? 10 : INFINITE;
        DWORD wait_status = WAIT_FAILED;

        for (;;) {
          wait_status = WaitForSingleObject(
              ProcessInformation.hProcess, timeout);

          if (wait_status == WAIT_OBJECT_0)
            break;

          if (wait_status == WAIT_TIMEOUT) {
            if (!build_stopping)
              continue;

            const DWORD process_id =
                GetProcessId(ProcessInformation.hProcess);

            if (process_id == 0 ||
                !GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, process_id)) {
              const DWORD error = GetLastError();
              cerr << "ENIGMA: GenerateConsoleCtrlEvent failed: "
                   << error << "\n";
            }

            wait_status = WaitForSingleObject(
                ProcessInformation.hProcess, INFINITE);
            break;
          }

          if (wait_status == WAIT_FAILED) {
            const DWORD error = GetLastError();
            cerr << "ENIGMA: WaitForSingleObject failed: "
                 << error << "\n";

            if (TerminateProcess(
                    ProcessInformation.hProcess,
                    ERROR_PROCESS_ABORTED))
            {
              const DWORD terminate_status =
                  WaitForSingleObject(
                      ProcessInformation.hProcess, INFINITE);
              if (terminate_status != WAIT_OBJECT_0)
                cerr << "ENIGMA: Failed to confirm process termination\n";
            }                 
          } else {
            cerr << "ENIGMA: Unexpected process wait result: "
                 << wait_status << "\n";
          }
          break;
        }

        if (wait_status != WAIT_OBJECT_0) {
          CloseHandle(ProcessInformation.hProcess);
          CloseHandle(ProcessInformation.hThread);
          close_redirect_handles();
          return -1;
        }

        if (!GetExitCodeProcess(ProcessInformation.hProcess, &result)) {
          const DWORD error = GetLastError();
          cerr << "ENIGMA: GetExitCodeProcess failed: "
               << error << "\n";
          CloseHandle(ProcessInformation.hProcess);
          CloseHandle(ProcessInformation.hThread);
          close_redirect_handles();
          return -1;
        }

        CloseHandle(ProcessInformation.hProcess);
        CloseHandle(ProcessInformation.hThread);
        close_redirect_handles();
      }
      else {
        const DWORD error = GetLastError();
        close_redirect_handles();
        cerr << "ENIGMA: Failed to create process `" << ename
             << "`: error " << error << ".\n";
        return -1;
      }
      return (int)result;
    }

    int e_execp(const char* cmd, string path)
    {
      for (size_t pos = 0; pos < path.size(); ++pos)
      {
        if (path[pos] != ':')
          continue;

        const bool drive_letter =
            pos > 0 &&
            ((path[pos - 1] >= 'A' && path[pos - 1] <= 'Z') ||
             (path[pos - 1] >= 'a' && path[pos - 1] <= 'z')) &&
            pos + 1 < path.size() &&
            (path[pos + 1] == '\\' || path[pos + 1] == '/') &&
            (pos == 1 || path[pos - 2] == ';' ||
             path[pos - 2] == ':');

        if (!drive_letter)
          path[pos] = ';';
      }


      const char* system_path = getenv("PATH");
      if (system_path && *system_path)
      {
        if (!path.empty() && path.back() != ';')
          path.push_back(';');
        path += system_path;
      }

      path.insert(0, "PATH=");
        
      const char *eCenviron[2] = { path.c_str(), NULL };
      return e_exec(cmd, eCenviron);
    }
#else
    #include <vector>
    #include <algorithm>
    #include <cstdlib>
    #include <csignal>

    #include <fcntl.h>
    #include <unistd.h>
    #include <sys/wait.h>
    #include <sys/stat.h>
    #include <sys/types.h>

    extern char **environ;
    const mode_t laxpermissions = S_IRUSR | S_IWUSR;

#if CURRENT_PLATFORM_ID == OS_MACOSX
    #include <libproc.h>
    #include <sys/proc_info.h>
    #include <crt_externs.h>
    #define environ (*_NSGetEnviron())
    extern char **environ;
#endif

    using std::vector;
 
    // Ensure that a descriptor remains available after execve(). 
    // dup2() clears FD_CLOEXEC when source and target differ. 
    // When they are identical, it does not. 
    static bool duplicate_for_exec(int source, int target) 
    { 
      if (source != target) 
        return dup2(source, target) != -1; 
 
      const int flags = fcntl(target, F_GETFD); 
      return flags != -1 && 
             fcntl(target, F_SETFD, flags & ~FD_CLOEXEC) != -1; 
    } 
    
    static int open_redirection_file(const string& path)
    {
      int fd;
      do {
        fd = open(path.c_str(),
                  O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW | 
                  O_NONBLOCK | O_NOCTTY,
                  laxpermissions);
      } while (fd == -1 && errno == EINTR);

      if (fd == -1)
        return -1;

      struct stat st;
      if (fstat(fd, &st) == -1)
      {
        const int error = errno;
        close(fd);
        errno = error;
        return -1;
      }

      if (!S_ISREG(st.st_mode))
      {
        close(fd);
        errno = EINVAL;
        return -1;
      }

      if (ftruncate(fd, 0) == -1)
      {
        const int error = errno;
        close(fd);
        errno = error;
        return -1;
      }

      return fd;
    }

#if CURRENT_PLATFORM_ID == OS_FREEBSD
    vector<pid_t> ProcIdFromParentProcId(pid_t parentProcId) {
      vector<pid_t> vec;+

      const int required_bytes =
          proc_listpids(PROC_ALL_PIDS, 0, nullptr, 0);

      if (required_bytes <= 0)
        return vec;

      const size_t pid_capacity =
          static_cast<size_t>(required_bytes) / sizeof(pid_t);

      if (pid_capacity == 0)
        return vec;


      vector<pid_t> proc_info(pid_capacity, 0);

     const size_t buffer_bytes =
          proc_info.size() * sizeof(pid_t);

      const int returned_bytes = proc_listpids(
          PROC_ALL_PIDS, 0,
          proc_info.data(),
          static_cast<int>(buffer_bytes));

      if (returned_bytes <= 0)
        return vec;

      const size_t returned_count =
          static_cast<size_t>(returned_bytes) / sizeof(pid_t);

      if (returned_count > proc_info.size())
        return vec;

      for (size_t i = 0; i < returned_count; ++i) {
        const pid_t process_id = proc_info[i];

       if (process_id <= 0)
          continue;

        if (parentProcId ==
            ParentProcIdFromProcId(process_id)) {
          vec.push_back(process_id);
          }
        }
        free(proc_info);
      }
      return vec;
    }
#elif CURRENT_PLATFORM_ID == OS_DRAGONFLY
    vector<pid_t> ProcIdFromParentProcId(pid_t parentProcId) {
      char errbuf[_POSIX2_LINE_MAX];
      vector<pid_t> vec; kinfo_proc *proc_info = nullptr; 
      const char *nlistf, *memf; nlistf = memf = "/dev/null";
      kd = kvm_openfiles(nlistf, memf, nullptr, O_RDONLY, errbuf); if (!kd) return vec;
      int cntp = 0; if ((proc_info = kvm_getprocs(kd, KERN_PROC_ALL, 0, &cntp))) {
        for (int i = 0; i < cntp; i++) {
          if (proc_info[i].kp_pid >= 0 && proc_info[i].kp_ppid >= 0 && 
            proc_info[i].kp_ppid == parentProcId) {
            vec.push_back(proc_info[i].kp_pid);
          }
        }
        free(proc_info);
      }
      return vec;
    }
#elif CURRENT_PLATFORM_ID == OS_MACOSX
    pid_t ParentProcIdFromProcId(pid_t procId) {
      proc_bsdinfo proc_info;
      if (proc_pidinfo(procId, PROC_PIDTBSDINFO, 0, &proc_info, sizeof(proc_info)) > 0) {
        return proc_info.pbi_ppid;
      }
      return -1;
    }

    vector<pid_t> ProcIdFromParentProcId(pid_t parentProcId) {
      vector<pid_t> vec;
      int cntp = proc_listpids(PROC_ALL_PIDS, 0, nullptr, 0);
      vector<pid_t> proc_info(cntp);
      std::fill(proc_info.begin(), proc_info.end(), 0);
      proc_listpids(PROC_ALL_PIDS, 0, &proc_info[0], sizeof(pid_t) * cntp);
      for (int i = cntp; i > 0; i--) {
        if (proc_info[i] == 0) { continue; }
        if (parentProcId == ParentProcIdFromProcId(proc_info[i])) {
          vec.push_back(proc_info[i]);
        }
      }
      return vec;
    }
#endif
#if CURRENT_PLATFORM_ID == OS_FREEBSD || CURRENT_PLATFORM_ID == OS_DRAGONFLY || CURRENT_PLATFORM_ID == OS_MACOSX
    void WaitForAllChildrenToDie(pid_t pid, int *status) {
      vector<pid_t> procId = ProcIdFromParentProcId(pid);
      if (procId.size()) {
        for (int i = 0; i < procId.size(); i++) {
          if (procId[i] == 0) { break; }
          WaitForAllChildrenToDie(procId[i], status);
          waitpid(procId[i], status, 0);
        }
      }
    }
#elif CURRENT_PLATFORM_ID == OS_LINUX
    void WaitForAllChildrenToDie(pid_t pid, int *status) {
      int child_status = 0;
      int* wait_status = status ? status : &child_status;      
      while (true) {
        const pid_t result = waitpid(pid, wait_status, __WALL);
        if (result > 0)
          continue;
        if (result == -1 && errno == EINTR)
          continue;
        if (result == -1 && errno == ECHILD)
          break;
        break;
      }
    }
#endif

   bool path_coerce(string &ename, const char* const* Cenviron)
{
    if (ename.empty())
        return false;
        
    // A path containing a slash is not searched through PATH.
    if (ename.find('/') != string::npos)
        return true;

    const char* path_env = nullptr;

    if (Cenviron) {
        for (const char* const* entry = Cenviron; *entry; ++entry) {
            if (strncmp(*entry, "PATH=", 5) == 0) {
                path_env = *entry + 5;
                break;
            }
        }
        // Do not silently use the parent process PATH
        // when an explicit environment was supplied.
        if (!path_env)
            return false;
    } else {
        path_env = getenv("PATH");        
    }

    if (!path_env)
        return false;

    const string path(path_env);
    size_t start = 0;

    while (start <= path.size()) {
        const size_t end = path.find(':', start);

        const string directory =
            path.substr(start, end == string::npos
                                   ? string::npos
                                   : end - start);

        // Empty PATH entries represent the current directory.
        // Do not search the current directory implicitly.
        if (!directory.empty()) {
            const string candidate = directory + "/" + ename;
            struct stat st;

            if (stat(candidate.c_str(), &st) == 0 &&
                S_ISREG(st.st_mode) &&
                access(candidate.c_str(), X_OK) == 0) {
                ename = candidate;
                return true;
            }
        }

        if (end == string::npos)
            break;

        start = end + 1;

    }
    return false;
}

    int e_exec(const char* fcmd, const char* *Cenviron)
    {
      if (fcmd == nullptr)
        return -1;
      if (!has_balanced_quotes(fcmd))
      {
        std::cerr << "ENIGMA: Unbalanced quotes in command\n";
        return -1;
      }
		
      while (is_useless(*fcmd))
        fcmd++;
      if (!*fcmd)
        return 0;

      bool qued; pt pos = 0;
      string ename = cutout_block(fcmd, pos, qued);
      if (ename == "")
        return 0;

      if (!path_coerce(ename, Cenviron)) {
        std::cerr << "ENIGMA: Executable not found in PATH: "
                  << ename << '\n';
        return -1;
      }
      string redirout, redirerr;
      vector<string> arguments;
      vector<char*> argv;

      try
      {
        arguments.push_back(ename);

      while (fcmd[pos])
      {
        int redirchr = 0;
        string pcur = cutout_block(fcmd, pos, qued);

        if (!pcur.empty() && !redirchr && !qued &&
        (  ((pcur[0] == '>' or pcur.substr(0,2) == "1>") and (redirchr = 1))
        or ((pcur.substr(0,2) == "2>") and (redirchr = 2))
        or ((pcur.substr(0,2) == "&>") and (redirchr = 3))
        ))
        {
          string of = (pcur[0] == '>')?
            pcur.length() == 1? cutout_block(fcmd, pos, qued) : pcur.substr(1):
            pcur.length() == 2? cutout_block(fcmd, pos, qued) : pcur.substr(2);

          if (of.empty())
          {
            std::cerr
                << "ENIGMA: Empty redirection filename\n";
            return -1;
          }
           
          if (redirchr & 1)
            redirout = of;
          if (redirchr & 2)
            redirerr = of;
        }
        else
        {
         arguments.push_back(pcur);
        }
      }

        argv.reserve(arguments.size() + 1);
        for (string& argument : arguments)
          argv.push_back(argument.data());
        argv.push_back(nullptr);
      // argv is already null-terminated.
      }
      catch (const std::bad_alloc&)
      {
        return -1;
      }

      // Prepare the environment before fork().
      // The child should not allocate memory before execve().
      vector<string> environment;
      vector<char*> usenviron;
      try
      {
        const auto has_environment_name =
            [&environment](const char* entry) -> bool
        {
          const char* separator = strchr(entry, '=');
          if (!separator || separator == entry)
            return false;

          const size_t name_length =
              static_cast<size_t>(separator - entry);
          for (const string& existing : environment)
          {
            const size_t existing_separator =
                existing.find('=');

           if (existing_separator == name_length &&
                memcmp(existing.data(), entry, name_length) == 0)
              return true;
          }

          return false;
        };

        if (Cenviron) {
          for (const char** i = Cenviron; *i; ++i) {
            const char* separator = strchr(*i, '=');
            if (!separator || separator == *i) {
              std::cerr
                  << "ENIGMA: Invalid environment entry\n";				
              return -1;
            }
			  
            if (!has_environment_name(*i))
             environment.emplace_back(*i);
          }
        }

        if (environ) {
          for (char** i = environ; *i; ++i) {
            if (!has_environment_name(*i))
              environment.emplace_back(*i);
          }
        }

        // Build the mutable pointer array only after all strings
        // have been stored. Do not modify environment afterwards.
        usenviron.reserve(environment.size() + 1);
        for (string& entry : environment)
          usenviron.push_back(entry.data());

        usenviron.push_back(nullptr);
      }
      catch (const std::bad_alloc&)
      {	  
        return -1;
      }

      int result = -1;
      pid_t fk = fork();

      if (fk < 0)
      {
        const int fork_error = errno;
        std::cerr << "ENIGMA: fork() failed: "
                  << strerror(fork_error) << std::endl;		  
        return -1;
      }
      
      if (!fk)
      {
        if (build_enable_stop && setpgid(0, 0) == -1) {
          static const char message[] =
              "ENIGMA: setpgid() failed in child process\n";
          (void)write(STDERR_FILENO, message,
                      sizeof(message) - 1);
          _exit(127);
         }		  
        // Redirect STDIN
        // Background process groups get SIGTTIN if
        // reading from the terminal.
        int infd = open("/dev/null", O_RDONLY | O_CLOEXEC); 
        if (infd == -1) {
          static const char message[] =
              "ENIGMA: Cannot open /dev/null\n";
          (void)write(STDERR_FILENO, message,
                      sizeof(message) - 1);
          _exit(127);
	  }
        if (!duplicate_for_exec(infd, STDIN_FILENO)) { 
          static const char message[] =
              "ENIGMA: Cannot redirect stdin\n";
          (void)write(STDERR_FILENO, message,
                      sizeof(message) - 1);			
          close(infd);
          _exit(127);
        }
        if (infd != STDIN_FILENO)
          close(infd);

        // Redirect STDOUT
        if (redirout == "") {
            int flags = fcntl(STDOUT_FILENO, F_GETFD);
            if (flags == -1 ||
                fcntl(STDOUT_FILENO, F_SETFD,
                      flags & ~FD_CLOEXEC) == -1)
              _exit(127);
          }
        else {
          const int filedes = open_redirection_file(redirout);
          if (filedes == -1) {
            static const char message[] =
                "ENIGMA: Cannot open stdout redirection file\n";
            (void)write(STDERR_FILENO, message,
                        sizeof(message) - 1);
            _exit(127);
          }
           if (!duplicate_for_exec(filedes, STDOUT_FILENO)) { 
            static const char message[] =
                "ENIGMA: Cannot redirect stdout\n";
            (void)write(STDERR_FILENO, message,
                        sizeof(message) - 1);			  
            close(filedes);
            _exit(127);
          }

          if (filedes != STDOUT_FILENO)
            close(filedes);

          if (redirerr == redirout &&
             !duplicate_for_exec(STDOUT_FILENO, STDERR_FILENO)) 
            _exit(127);
        }

        // Redirect STDERR
        if (redirerr == "") {
            int flags = fcntl(STDERR_FILENO, F_GETFD);
            if (flags == -1 ||
                fcntl(STDERR_FILENO, F_SETFD,
                      flags & ~FD_CLOEXEC) == -1)
              _exit(127);
          }
        else if (redirerr != redirout) {
          const int filedes = open_redirection_file(redirerr);
          if (filedes == -1) {
            static const char message[] =
                "ENIGMA: Cannot open stderr redirection file\n";
            (void)write(STDERR_FILENO, message,
                        sizeof(message) - 1);
            _exit(127);
       }
          if (!duplicate_for_exec(filedes, STDERR_FILENO)) {
            static const char message[] =
                "ENIGMA: Cannot redirect stderr\n";
            (void)write(STDERR_FILENO, message,
                        sizeof(message) - 1);			  
            close(filedes);
            _exit(127);
          }

          if (filedes != STDERR_FILENO)
            close(filedes);
        }

        execve(ename.c_str(),
               argv.data(),
               usenviron.data());

        const int exec_error = errno;
        static const char prefix[] =
            "ENIGMA: execve() failed, errno=";
        char message[96];
        size_t length = 0;

        for (size_t i = 0; i < sizeof(prefix) - 1; ++i)
            message[length++] = prefix[i];

        char digits[sizeof(unsigned int) * 3];
        size_t digit_count = 0;
        unsigned int error_value =
            static_cast<unsigned int>(exec_error);

        do {            digits[digit_count++] =
                static_cast<char>('0' + error_value % 10);
            error_value /= 10;
        } while (error_value != 0);

        while (digit_count > 0)
            message[length++] = digits[--digit_count];

        message[length++] = '\n';

        size_t written = 0;
        while (written < length) {
            const ssize_t count = write(
                STDERR_FILENO, message + written,
                length - written);

            if (count > 0) {
                written += static_cast<size_t>(count);
            } else if (count == -1 && errno == EINTR) {
                continue;
            } else {
                break;
            }
        }
              
        _exit(127);
      }

      if (build_enable_stop && setpgid(fk, fk) == -1) {
        const int error = errno;
        if (error != EACCES && error != ESRCH) {
          std::cerr << "ENIGMA: setpgid() failed: "
                    << strerror(error) << std::endl;
        }
      }
     
      bool process_finished = false;
      bool stop_sent = false;

      while (!process_finished) {
        const pid_t wait_result =
            waitpid(fk, &result, build_enable_stop ? WNOHANG : 0);

        if (wait_result == fk) {
          process_finished = true;
        } else if (wait_result == 0) {
          if (build_stopping && !stop_sent) {
            if (kill(-fk, SIGINT) == -1) {
              const int signal_error = errno;
              if (signal_error != ESRCH)
              std::cerr << "ENIGMA: kill() failed: "
                        << strerror(signal_error) << std::endl;
            }
            stop_sent = true;
          }
          usleep(10000);
        } else if (wait_result == -1) {
          if (errno == EINTR)
            continue;

          if (errno == ECHILD) {
            std::cerr << "ENIGMA: Child process is no longer waitable\n";
            return -1;
          }
            
          const int wait_error = errno;
          std::cerr << "ENIGMA: waitpid() failed: "
                    << strerror(wait_error) << std::endl;
          return -1;
        }
      }

      if (stop_sent) {
        int child_status = 0;
        WaitForAllChildrenToDie(-fk, &child_status);
      }

      if (WIFEXITED(result))
        return WEXITSTATUS(result);
      if (WIFSIGNALED(result))
        return 128 + WTERMSIG(result);
      return -1;
    }

    int e_execp(const char* cmd, string path)
    {
      path.insert(0, "PATH=");
      if (path != "PATH=") path += ":";
      const char* env_path = std::getenv("PATH");
      path += env_path ? env_path : "";
      const char *Cenviron[2] = { path.c_str(), NULL };
      return e_exec(cmd, Cenviron);
    }
#endif

int e_execs(string cmd)                                        { return e_exec(cmd.c_str()); }
int e_execs(string cmd, string cat1)                           { return e_exec((cmd + " " + cat1).c_str()); }
int e_execs(string cmd, string cat1, string cat2)              { return e_exec((cmd + " " + cat1 + " " + cat2).c_str()); }
int e_execs(string cmd, string cat1, string cat2, string cat3) { return e_exec((cmd + " " + cat1 + " " + cat2 + " " + cat3).c_str()); }

int e_execsp(string cmd, string path)                                        { return e_execp(cmd.c_str(), path); }
int e_execsp(string cmd, string cat1, string path)                           { return e_execp((cmd + " " + cat1).c_str(), path); }
int e_execsp(string cmd, string cat1, string cat2, string path)              { return e_execp((cmd + " " + cat1 + " " + cat2).c_str(), path); }
int e_execsp(string cmd, string cat1, string cat2, string cat3, string path) { return e_execp((cmd + " " + cat1 + " " + cat2 + " " + cat3).c_str(), path); }

