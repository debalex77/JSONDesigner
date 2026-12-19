add_library(JSONDesignerCore STATIC reportbook.h reportbook.cpp reportxlsx.h reportxlsx.cpp reportvalidator.h reportvalidator.cpp reportstructure_p.h
    reportnumberformat.h reportnumberformat.cpp reportvalueformatter.h reportvalueformatter.cpp reportpdf.h reportpdf.cpp reportpagination.h reportpagination.cpp reportrenderer.h reportrenderer.cpp reportpagesettings.h reportpagesettings.cpp reportunits.h reportlayout.h reportlayout.cpp reportengine.h reportengine.cpp reporttypes.h reportserializer.cpp reportdocument.cpp reportdocument.h)
target_include_directories(JSONDesignerCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(JSONDesignerCore PUBLIC cxx_std_20)
target_link_libraries(JSONDesignerCore PUBLIC Qt6::Core Qt6::Gui)

add_library(JSONDesignerWidgets STATIC reportvalidation.ui parameterinput.h parameterinput.cpp reportprint.h reportprint.cpp reportpreviewwidget.h reportpreviewwidget.cpp documentpreview.ui printcopyeditor.ui pagebandeditor.ui pagesettingsdialog.ui pagesettingsdialog.cpp reportruler.h reportruler.cpp cellformatdialog.h cellformatdialog.cpp cellnumberformat.cpp cellformatdialog.ui
    reportsearchbar.h reportsearchbar.cpp reportsearchbar.ui reportheaderview.h reportheaderview.cpp preferences.cpp tsv.cpp tsv.h instancetable.cpp instancetable.h instancetable.ui generationdialog.cpp generationdialog.ui parameterpreview.ui imageeditor.ui areaeditor.ui newreport.ui jsondesigner.ui jsondesigner.cpp jsondesigner.h reporttable.cpp reporttable.h)
target_link_libraries(JSONDesignerWidgets PUBLIC JSONDesignerCore Qt6::Widgets Qt6::PrintSupport)
set_property(SOURCE jsondesigner.cpp APPEND PROPERTY
    COMPILE_DEFINITIONS JSONDESIGNER_VERSION="${JSONDesigner_VERSION}")

qt6_add_translations(JSONDesignerWidgets
    SOURCE_TARGETS JSONDesignerWidgets JSONDesignerCore
    TS_FILES
        ../translations/designer_en.ts
        ../translations/designer_ru.ts
    RESOURCE_PREFIX "/i18n"
    LUPDATE_OPTIONS -locations none
)

# Pentru tema luminoasă generăm variante vectoriale fără a modifica SVG-urile sursă.
function(designer_icons collection root)
    set(files)
    foreach(icon IN LISTS ARGN)
        set(color "#285783")
        if(icon MATCHES "^(region_)?add$")
            set(color "#008064")
        elseif(icon STREQUAL "remove")
            set(color "#C03943")
        elseif(icon STREQUAL "open")
            set(color "#C26809")
        elseif(icon MATCHES "^save")
            set(color "#1665CC")
        elseif(icon STREQUAL "preview")
            set(color "#007F77")
        elseif(icon STREQUAL "generate")
            set(color "#7942C1")
        elseif(icon MATCHES "^(undo|redo|zoom_)")
            set(color "#2369A8")
        elseif(icon MATCHES "^(merge|split)")
            set(color "#087D87")
        endif()
        set(source "${root}/light/${icon}.svg")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
        file(READ "${source}" svg)
        string(REPLACE "#303844" "${color}" svg "${svg}")
        set(light "${CMAKE_CURRENT_BINARY_DIR}/${collection}/light/${icon}.svg")
        file(CONFIGURE OUTPUT "${light}" CONTENT "@svg@" @ONLY)
        set(dark "${root}/dark/${icon}.svg")
        set_source_files_properties("${light}" PROPERTIES QT_RESOURCE_ALIAS "light/${icon}.svg")
        set_source_files_properties("${dark}" PROPERTIES QT_RESOURCE_ALIAS "dark/${icon}.svg")
        list(APPEND files "${light}" "${dark}")
    endforeach()
    qt6_add_resources(JSONDesignerWidgets designer_${collection}
        PREFIX "/designer/${collection}" FILES ${files})
endfunction()

designer_icons(icons "${CMAKE_CURRENT_SOURCE_DIR}/../other_source/JSONDesigner_SVG_icons_complete"
    open save save_as preview generate undo redo merge_cells split_cells
    font_bold font_italic font_underline
    align_left align_center align_right align_vertical_top align_vertical_middle
    align_vertical_bottom border_left border_right border_top border_bottom border_all border_none zoom_in zoom_out zoom_reset)
designer_icons(borders "${CMAKE_CURRENT_SOURCE_DIR}/../other_source/JSONDesigner_border_styles/icons"
    line_none line_thin line_dotted line_medium line_thick line_double line_dashed)
qt6_add_resources(JSONDesignerWidgets designer_styles PREFIX "/designer" FILES buttons.qss)
qt6_add_resources(JSONDesignerWidgets border_outline PREFIX "/designer"
    FILES icons/light/print.svg icons/dark/print.svg icons/light/export_pdf.svg icons/dark/export_pdf.svg icons/light/preview_pages.svg icons/dark/preview_pages.svg
    icons/light/export_xlsx.svg icons/dark/export_xlsx.svg icons/light/fit_width.svg icons/dark/fit_width.svg
    icons/light/view_document.svg icons/dark/view_document.svg
    icons/light/page_settings.svg icons/dark/page_settings.svg
    icons/light/format_painter.svg icons/dark/format_painter.svg
    icons/light/clear_formatting.svg icons/dark/clear_formatting.svg
    icons/light/border_outline.svg icons/dark/border_outline.svg
    icons/light/border_horizontal.svg icons/dark/border_horizontal.svg
    icons/light/border_vertical.svg icons/dark/border_vertical.svg)
designer_icons(actions "${CMAKE_CURRENT_SOURCE_DIR}/../other_source/JSONDesigner_action_icons/icons"
    add edit remove)
designer_icons(regions "${CMAKE_CURRENT_SOURCE_DIR}/../other_source/JSONDesigner_region_report_icons/icons"
    region_add region_edit)
