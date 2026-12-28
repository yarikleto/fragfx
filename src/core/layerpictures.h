#pragma once
#include "encoder.h"
#include "layers.h"
#include "passes.h"

namespace layerpictures {

encoder::Preset PresetOf(const layers::Layer &layer, encoder::Preset recording);
encoder::Picture ForFile(const layers::Layer &layer, const passes::Frame &frame);
const cutout::Bgra &ForWindow(const layers::List &list, const passes::Frame &frame);

}
