#pragma once
#include "effects.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace effects {

struct Moment {
    unsigned long long picture = 0;
    double seconds = 0, step = 1.0 / 60;
    bool isFirst = false, isRecorded = false;
};

class Canvas {
public:
    explicit Canvas(Size size);
    ~Canvas();
    Canvas(const Canvas &) = delete;

    void Use(const Loaded &loaded);
    void Draw(unsigned color, unsigned depth, unsigned into, const Moment &moment);
    const std::map<std::string, std::string> &Problems() const { return problems_; }

private:
    struct Texture;
    struct Pass;
    struct Made;
    struct Step {
        Made *made;
        std::string technique;
    };
    void MakeTextures(const Loaded &loaded);
    std::unique_ptr<Made> Make(const File &file);
    std::string MakePasses(Made &made, const std::string &technique);
    void Forget();
    void DrawOnce(unsigned color, unsigned depth, const Moment &moment);
    void DrawPass(const Pass &pass);
    void Fill(Made &made, const Moment &moment);

    Size size_;
    std::map<std::string, std::unique_ptr<Texture>> textures_;
    std::vector<std::unique_ptr<Made>> made_;
    std::vector<Step> steps_;
    std::map<std::string, std::string> problems_;
    std::unique_ptr<Texture> back_, colorIn_, depthIn_;
    unsigned corners_ = 0;
};

}
