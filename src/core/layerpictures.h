#pragma once
#include "encoder.h"
#include "layers.h"
#include "passes.h"

namespace layerpictures {

encoder::Picture ForFile(const layers::Layer &layer, formats::Source source, const passes::Frame &frame);
const cutout::Bgra &ForWindow(const layers::List &list, const passes::Frame &frame);

}
