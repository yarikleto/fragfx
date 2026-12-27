// Makes the pictures of layers out of what the game has drawn, for files and for the window.
#pragma once
#include "encoder.h"
#include "layers.h"
#include "passes.h"

namespace layerpictures {

encoder::Preset PresetOf(const layers::Layer &layer, encoder::Preset recording);
// What the encoder expects for that preset.
encoder::Picture ForFile(const layers::Layer &layer, const passes::Frame &frame);
// One layer in full size, or several beside each other. Transparent parts have a checkered background.
const cutout::Bgra &ForWindow(const layers::List &list, const passes::Frame &frame);

} // namespace layerpictures
