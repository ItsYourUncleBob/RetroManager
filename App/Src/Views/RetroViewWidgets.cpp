#include "Views/RetroViewWidgets.h"

#include <memory>
#include <string>

#include "Binding/GDEBoundProperty.h"
#include "DDProperty.h"
#include "Data/RetroDescriptionWidgets.h"
#include "Properties/GDECollectionRow.h"
#include "Properties/GDEWidgetFactory.h"
#include "Views/RetroSystemRow.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// The factory gives the whole property the widget its attribute names, and the library's list editor then asks for the element rows
// with the attribute passed down. So a list property gets the collection row back and each element the system row.
std::unique_ptr<GDERowWidget> CreateSystemRow(GDESelectionBinder& binder, const GDEBoundProperty& property, bool compact)
{
    if (property.property != nullptr && property.property->IsCollection())
        return std::make_unique<GDECollectionRow>(binder, property, compact);
    return std::make_unique<RetroSystemRow>(binder, property, compact);
}

} // namespace

void RetroViewWidgets::Register()
{
    GDEWidgetFactory::Register(std::string(RetroDescriptionWidgets::SystemPicker), &CreateSystemRow);
}

} // namespace RetroManager
