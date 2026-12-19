# JSONDesigner

![Qt 6.9.3](https://img.shields.io/badge/Qt-6.9.3-41CD52?logo=qt&logoColor=white)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![CMake 3.21+](https://img.shields.io/badge/CMake-3.21%2B-064F8C?logo=cmake&logoColor=white)
![Platforme: Linux și Windows](https://img.shields.io/badge/Platforme-Linux%20%7C%20Windows-64748B)

JSONDesigner este un editor vizual C++/Qt pentru machete de documente tabelare în format JSON, inspirat de editorul de machete din 1C:Предприятие. Poate fi folosit ca aplicație independentă sau integrat într-o altă aplicație C++/Qt.

- Editează celule, formatare, imagini și regiuni denumite într-un editor tabelar cu Undo/Redo.
- Generează documente din machete cu parametri și regiuni repetabile, fără a modifica macheta.
- Previzualizează documentul paginat, configurează pagina, tipărește sau exportă în PDF și XLSX.

## Cerințe

- Linux (Debian) sau Windows.
- Compilator cu suport C++20, compatibil cu kitul Qt instalat.
- Qt 6.9.3: Core, Gui, Widgets, PrintSupport și LinguistTools; Qt Test pentru teste.
- CMake 3.21+, Ninja și ccache.

## Compilare și utilizare

Din rădăcina proiectului, indică prin `CMAKE_PREFIX_PATH` directorul kitului Qt 6.9.3 (de exemplu, cel care conține `lib/cmake/Qt6`):

```sh
cmake -S . -B build/local -G Ninja -DCMAKE_PREFIX_PATH="/cale/către/kitul-Qt" -DJSONDESIGNER_BUILD_TESTS=ON
cmake --build build/local --parallel
ctest --test-dir build/local --output-on-failure
```

Configurează o singură dată pentru fiecare kit. Pentru compilările ulterioare, refolosește directorul de build.

Aplicația pornește cu [macheta de factură inclusă](examples/invoice.json) dacă nu primește un fișier. Pe Linux:

```sh
./build/local/app/JSONDesignerApp
./build/local/app/JSONDesignerApp examples/invoice.json
```

Pe Windows, executabilul este `build/local/app/JSONDesignerApp.exe` pentru configurația Ninja de mai sus.

Pentru a verifica dacă o machetă își păstrează conținutul JSON la încărcare și salvare fără editare, folosește comanda de mai jos. Fișierul original nu este modificat.

```sh
./build/local/app/JSONDesignerApp --check-compatibility examples/invoice.json
```

## Componente

| Target CMake | Rol |
| --- | --- |
| `JSONDesignerCore` | Modelul documentului, serializare, validare, generare și paginare. Nu depinde de Qt Widgets. |
| `JSONDesignerWidgets` | Editorul, previzualizarea și tipărirea. |
| `JSONDesignerApp` | Aplicația grafică independentă. |

Pentru integrare prin `add_subdirectory()`, leagă aplicația gazdă la `JSONDesignerCore` sau `JSONDesignerWidgets`, în funcție de necesități. Opțiunea `JSONDESIGNER_BUILD_APP` este activată implicit doar la compilarea proiectului ca proiect principal.

Formatul machetelor este descris în [specificația JSON](docs/JSON_FORMAT.md).
