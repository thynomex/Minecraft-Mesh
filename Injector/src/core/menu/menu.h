#pragma once

class Menu {
public:
    void Render();
private:
    void DrawHeader(float width);
    void DrawProcessList(float width);
    void DrawDllSelector(float width);
    void DrawActionButtons(float width);
};
