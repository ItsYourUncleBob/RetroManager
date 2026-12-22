#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// Base of the ordered image manipulations that are children of a mix layer: they are applied in child order to the loaded image
// before it becomes the layer's content. Data only here; applying them comes with the compositor.
class ImageOperation : public GDItem
{
    GD_CLASS_ABSTRACT(ImageOperation, GDItem)

public:
    ImageOperation();
    ~ImageOperation() override;
};

} // namespace RetroManager
