#include "core.h"
#include "window/window.h"

Core::Core() {}
Core::~Core() {}

void Core::Run() {
    Window window;
    if (!window.Create()) return;
    window.RunLoop();
}
