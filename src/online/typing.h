#pragma once
// OURS: a code typed at the keyboard. While a page of the online screens takes one, the window's letters and digits are the page's and not the controls' (the arrows, Enter and Escape stay the controls'), and a code pasted with Ctrl+V
// comes as if it were typed. The window (src/host/live/window.cpp) writes, the page reads; both on the thread that draws, but the window's side is another library's, so the words between them live here.
#include <mutex>
#include <string>
#include <string_view>

namespace kamata::online {

class Typing {
 public:
  static constexpr char kErase = '\b';

  // The page's: said each tick it takes a code, so that a page that is left never keeps the keyboard.
  void want();
  std::string take();                       // what was typed since the last call
  void copyOut(std::string_view text);      // for the clipboard

  // The window's.
  void tick();                              // once a sample of the controls
  bool wanted() const;
  void typed(std::string_view text);
  std::string takeCopy();                   // empty: nothing to put in the clipboard

 private:
  mutable std::mutex lock_;
  int wanted_ = 0;                          // the samples left of the last `want`
  std::string typed_, copy_;
};

Typing& typing();   // the program's one keyboard

}  // namespace kamata::online
