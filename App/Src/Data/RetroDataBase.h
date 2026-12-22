#pragma once

// What every RetroManager data class header needs: the description macros and the library names the macros expect to find
// unqualified (a base class is written without a namespace, because its name is also stored as text).

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Color.h"
#include "DateTime.h"
#include "GDComponent.h"
#include "GDItem.h"
#include "GDMacros.h"
#include "GDProject.h"
#include "Vector.h"

namespace RetroManager
{

using GenericData::Color;
using GenericData::DateTime;
using GenericData::GDComponent;
using GenericData::GDItem;
using GenericData::GDProject;
using GenericData::Vector2;

} // namespace RetroManager
