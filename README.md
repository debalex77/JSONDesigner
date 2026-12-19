# JSONDesigner

![Qt 6.9.3](https://img.shields.io/badge/Qt-6.9.3-41CD52?logo=qt&logoColor=white)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![CMake 3.21+](https://img.shields.io/badge/CMake-3.21%2B-064F8C?logo=cmake&logoColor=white)
![Platforms: Linux and Windows](https://img.shields.io/badge/Platforms-Linux%20%7C%20Windows-64748B)

JSONDesigner is a visual C++/Qt editor for JSON-based tabular report templates, inspired by the template editor in 1C:Enterprise. It can run as a standalone application or be integrated into another C++/Qt application.

- Edit cells, formatting, images, and named regions in a table editor with undo and redo.
- Generate documents from templates with parameters and repeatable regions without changing the original template.
- Preview paginated documents, adjust page settings, print, and export to PDF or XLSX.

## Requirements

- Linux (Debian) or Windows.
- A C++20 compiler compatible with the installed Qt kit.
- Qt 6.9.3: Core, Gui, Widgets, PrintSupport, and LinguistTools. Qt Test is required to build the tests.
- CMake 3.21+, Ninja, and ccache.

## Build and run

From the project root, set `CMAKE_PREFIX_PATH` to the Qt 6.9.3 kit directory (for example, the directory containing `lib/cmake/Qt6`):

```sh
cmake -S . -B build/local -G Ninja -DCMAKE_PREFIX_PATH="/path/to/Qt-kit" -DJSONDESIGNER_BUILD_TESTS=ON
cmake --build build/local --parallel
ctest --test-dir build/local --output-on-failure
```

Configure once per kit, then reuse the build directory for incremental builds.

The application opens the [included invoice template](examples/invoice.json) if no file is specified. On Linux:

```sh
./build/local/app/JSONDesignerApp
./build/local/app/JSONDesignerApp examples/invoice.json
```

On Windows, the Ninja configuration above produces `build/local/app/JSONDesignerApp.exe`.

The application version appears in the window title and under **Help → About JSONDesigner**.
To check it without opening the graphical interface, run:

```sh
./build/local/app/JSONDesignerApp --version
```

To check whether loading and saving a template without edits preserves its JSON content, run the command below. It does not modify the original file.

```sh
./build/local/app/JSONDesignerApp --check-compatibility examples/invoice.json
```

## Components

| CMake target | Role |
| --- | --- |
| `JSONDesignerCore` | Document model, serialization, validation, generation, and pagination. Does not depend on Qt Widgets. |
| `JSONDesignerWidgets` | Editor, preview, and printing. |
| `JSONDesignerApp` | Standalone graphical application. |

To integrate JSONDesigner using `add_subdirectory()`, link the host application against `JSONDesignerCore` or `JSONDesignerWidgets`, depending on your needs. The `JSONDESIGNER_BUILD_APP` option is enabled by default only when JSONDesigner is the top-level CMake project.

See the [JSON format specification](docs/JSON_FORMAT.md) (in Romanian) for details on the template format.
