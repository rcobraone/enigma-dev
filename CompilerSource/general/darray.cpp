//This file is entirely for debug.
//Same GPL copyright applies as in header.

#include <iostream>

void post_access_watch(unsigned i, unsigned sz, unsigned all)
{
  if (i >= sz)
  {
    std::cerr
        << "ENIGMA: Array access out of bounds.\n"
        << "Index: " << i << '\n'
        << "Array size: " << sz << '\n'
        << "Total size: " << all << '\n'
        << "This is not necessarily fatal, but may cause "
           "undefined behavior.\n";
  }
}
