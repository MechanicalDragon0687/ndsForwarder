#include <citro2d.h>
#include <vector>
#include <string>

class Dialog {
    private:
    std::vector<std::string> options;
    std::vector<std::string> message;
    C3D_RenderTarget* target;
    float x,y,width,height;
    unsigned int selected;
    const C2D_Image* icon = nullptr;
    std::string scrollingSubtitle;
    u64 animationStart = 0;
    void draw();
    void wrapText(std::string text);
    public:
    int handle();
    Dialog& setIcon(const C2D_Image* image);
    Dialog& setScrollingSubtitle(const std::string& text);
    Dialog(C3D_RenderTarget* target, float x, float y, float width, float height, std::string message, std::initializer_list<std::string> options, int defaultChoice=0);
    Dialog(C3D_RenderTarget* target, float x, float y, float width, float height, std::initializer_list<std::string> message, std::initializer_list<std::string> options, int defaultChoice=0);
    Dialog(C3D_RenderTarget* target, float x, float y, float width, float height, const std::vector<std::string>& message, std::initializer_list<std::string> options, int defaultChoice=0);
    
};
