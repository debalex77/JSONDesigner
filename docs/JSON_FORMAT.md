# JSON_FORMAT.md

# Specificația formatului JSON — JSONDesigner

Versiunea specificației: 1.0 (Draft)

## 1. Scop

Formatul JSON descrie machetele documentelor tabelare
utilizate de JSONDesigner.

Formatul este independent de:

- interfața grafică;
- sistemul de operare;
- rezoluția ecranului;
- imprimantă;
- aplicația care generează documentul.

Documentul JSON reprezintă macheta, nu documentul
final completat cu date.

## 2. Structura documentului

Obiectul JSON principal conține:

| Proprietate | Tip    | Descriere             |
|-------------|--------|-----------------------|
| areas       | object | Regiuni pe rânduri    |
| areaSettings | object | Proprietăți de paginare ale regiunilor pe rânduri (opțional) |
| columnAreas | object | Regiuni pe coloane (opțional) |
| cells       | array  | Celulele documentului |
| columns     | array  | Lățimea coloanelor    |
| fonts       | array  | Colecția de fonturi   |
| images      | array  | Imagini               |
| locale      | string | Localizarea implicită a documentului (opțională, §6.11) |
| page        | object | Setările paginii      |
| rows        | array  | Proprietățile rândurilor |
| source      | string | Identificarea sursei  |

Toți indicii rândurilor și coloanelor încep de la 0.

Ordinea proprietăților obiectelor JSON nu este
semnificativă.

Ordinea elementelor din arrays trebuie păstrată.

## 3. source

Identificatorul textual al sursei documentului.

Exemplu:

    "source": "payment invoice"

Nu reprezintă obligatoriu denumirea fișierului.

## 4. columns

Array de valori numerice care definesc lățimea
coloanelor documentului.

Exemplu:

    "columns": [15, 35.5, 80, 25, 24.5]

Indexul elementului reprezintă indexul coloanei.

Lățimile se exprimă în milimetri. Editorul propune 18 mm și permite
valori de la 0,01 mm, cu două zecimale. Nu există conversie implicită
din unitățile machetelor vechi. Exemplul invoice.json a fost recalibrat
la 180 mm lățime totală, păstrând proporțiile coloanelor.

Valorile originale trebuie păstrate fără conversii
ireversibile.

Zoom-ul designerului nu modifică aceste valori.

## 5. rows

Array de obiecte care definesc proprietățile
rândurilor documentului.

Exemplu:

    "rows": [
        {"height": 0},
        {"height": 6.5},
        {"height": 0}
    ]

Proprietăți:

| Proprietate | Tip    | Descriere          |
|-------------|--------|--------------------|
| height      | number | Înălțimea rândului |

Înălțimile pozitive sunt fixe, în milimetri. Editorul propune 6 mm.
Valoarea 0 activează înălțimea automată. Aceasta se recalculează după
conținut, font, transferul textului și lățimea celulelor unite.
Un rând automat gol folosește 6 mm. Pentru celulele unite pe verticală,
spațiul suplimentar se distribuie între rândurile automate.
Calculul nu înlocuiește valoarea 0 la salvare.

Redimensionarea explicită și ajustarea punctuală după conținut scriu
dimensiuni în mm, cu precizia de 0,01 mm. Dacă se dimensionează explicit
un rând suplimentar, editorul completează lista până la el cu rânduri
automate. Zoomul și previzualizarea nu modifică dimensiunile din JSON.

## 6. cells

Array de obiecte care descriu celulele documentului.

Documentul utilizează un model sparse table.

Nu este obligatoriu ca fiecare poziție din tabel
să aibă un obiect corespunzător în cells.

Exemplu:

    {
        "row": 1,
        "col": 2,
        "rowSpan": 1,
        "colSpan": 5,
        "font": 0,
        "text": "",
        "parameter": "Organization",
        "borders": {},
        "numberFormat": null,
        "hAlign": "left",
        "vAlign": "top",
        "wrap": false
    }

### 6.1. Proprietățile celulei

| Proprietate  | Tip            |
|--------------|----------------|
| row          | integer        |
| col          | integer        |
| rowSpan      | integer        |
| colSpan      | integer        |
| font         | integer        |
| text         | string         |
| parameter    | string         |
| template     | boolean        |
| borders      | object         |
| numberFormat | null / object  |
| hAlign       | string         |
| vAlign       | string         |
| wrap         | boolean        |
| textColor    | string / null, opțional |
| backgroundColor | string / null, opțional |

### 6.2. Poziția celulei

row reprezintă indexul rândului.

col reprezintă indexul coloanei.

Perechea (row, col) identifică unic celula.

Nu sunt permise două celule cu aceeași poziție.

### 6.3. Celule unite

rowSpan reprezintă numărul de rânduri ocupate.

colSpan reprezintă numărul de coloane ocupate.

Valorile trebuie să fie >= 1.

Exemplu:

    {
        "row": 1,
        "col": 2,
        "rowSpan": 2,
        "colSpan": 3
    }

Celula ocupă:

- rândurile 1–2;
- coloanele 2–4.

Celula principală este poziționată în colțul
stânga-sus al regiunii unite.

Nu sunt permise suprapuneri între celulele unite.

### 6.4. Celule inexistente

O poziție care nu este prezentă în cells
reprezintă o celulă implicită.

Afișarea unei celule implicite nu trebuie
să creeze automat un obiect în cells.

Proprietățile implicite trebuie definite centralizat.

### 6.5. Tipurile de conținut

Sunt definite trei tipuri de conținut:

- Text
- Parameter
- Template

Acestea corespund conceptelor din 1C:

- Текст
- Параметр
- Шаблон

#### Text

    {
        "text": "Furnizor",
        "parameter": ""
    }

Reprezintă text static.

#### Parameter

    {
        "text": "",
        "parameter": "Organization"
    }

Valoarea este furnizată de motorul de raportare.

În designer poate fi afișată astfel:

    <Organization>

Caracterele < și > sunt elemente de afișare,
nu fac parte din denumirea parametrului.

#### Template

    {
        "text": "FACTURA nr. [Number]",
        "parameter": "",
        "template": true
    }

Parametrii sunt delimitați prin [ și ].

Exemplu cu mai mulți parametri:

    "[BankAccountNumber] la [BankName]"

Regula propusă pentru identificarea tipului:

1. template == true: Template.
2. parameter nu este gol: Parameter.
3. În celelalte cazuri: Text.

Absența proprietății template este echivalentă
funcțional cu false.

Substituția parametrilor nu modifică macheta.

### 6.6. Alinierea orizontală

Proprietatea hAlign.

Valori observate:

| Valoare | Qt             |
|---------|----------------|
| left    | Qt::AlignLeft  |
| center  | Qt::AlignHCenter |
| right   | Qt::AlignRight |

Alte valori necesită documentare.

### 6.7. Alinierea verticală

Proprietatea vAlign.

| Valoare | Qt               |
|---------|------------------|
| top     | Qt::AlignTop     |
| center  | Qt::AlignVCenter |
| bottom  | Qt::AlignBottom  |

### 6.8. Transferul textului

Proprietatea wrap.

    "wrap": true

Permite transferul automat al textului
pe mai multe rânduri.

    "wrap": false

Dezactivează transferul automat.

Caracterele newline explicite trebuie păstrate.

### 6.9. Fontul celulei

Proprietatea font reprezintă indexul fontului
din colecția fonts.

Exemplu:

    "font": 2

Semnificația font = -1 trebuie confirmată.

Interpretare propusă: fontul implicit al documentului.

Nu se va înlocui valoarea -1 la salvare.

### 6.10. Borduri

Proprietatea borders descrie bordurile celulei.

Exemplu:

    "borders": {
        "left": 4,
        "right": 3,
        "top": 3,
        "bottom": 4
    }

Laturi suportate:

- left
- right
- top
- bottom

Fiecare latură folosește un cod întreg independent.

| Cod JSON | Stil confirmat |
|---|---|
| 0 | Fără bordură |
| 1 | Linie subțire |
| 2 | Linie punctată |
| 3 | Linie medie |
| 4 | Linie groasă |
| 5 | Linie dublă |
| 6 | Linie întreruptă |

O latură absentă nu are bordură explicită. La încărcare și salvare
se păstrează diferența dintre o latură absentă și codul explicit 0.
Codurile necunoscute se păstrează fără a li se atribui un stil.
Codurile JSON se interpretează independent de Qt::PenStyle.

În editor, la zoom 100%, liniile continue au grosimi vizuale de
1, 2 și 3 pixeli logici. Linia dublă are două trasee separate.
Aceste valori și culoarea de afișare sunt convenții ale editorului.
Formatul JSON nu specifică grosimi fizice sau culori pentru tipărire.

Exemplu fără borduri explicite:

    "borders": {}

### 6.11. Formatarea valorilor și localizarea

Câmpul opțional `numberFormat` al celulei descrie reprezentarea unei valori
tipizate. Absența câmpului și valoarea `null` înseamnă afișare automată,
cu conversia Qt în text. La salvare se păstrează distincția dintre ele.
Formatarea afectează numai afișarea. Valoarea originală și macheta rămân intacte.

Un obiect de format are câmpul obligatoriu `type`, cu una dintre valorile
`number`, `currency`, `percent`, `date`, `time`, `datetime`, `boolean` sau
`template`. Proprietățile cunoscute trebuie să corespundă tipului.
Proprietățile necunoscute se păstrează, inclusiv cele cu valoarea `null`.

#### Localizarea

La rădăcina documentului și în orice obiect de format se poate indica
`"locale": "ro_MD"`. Se acceptă un nume canonic recunoscut de
`QLocale::name()`, de exemplu `ro_MD`, `ru_RU`, `en_US` sau `C`.
Un nume necunoscut, un șir gol sau o valoare de alt tip este o eroare.
Pentru moștenire se omite câmpul.

Prioritatea în ordine descrescătoare este formatul parametrului, formatul
celulei, documentul, apoi localizarea implicită Qt a aplicației gazdă.
Limba interfeței nu este stocată în raport. Separatorii expliciți au
prioritate asupra celor furnizați de localizare.

#### Numere, sume și procente

Exemplu pentru cantitate, cu rezultat `1 250,126` pentru valoarea 1250.1258

    "numberFormat": {
        "type": "number",
        "decimals": 3,
        "decimalSeparator": ",",
        "groupSeparator": " ",
        "trimTrailingZeros": true,
        "zeroText": ""
    }

| Câmp comun celor trei tipuri | Valori | Implicit |
|---|---|---|
| `decimals` | Întreg între 0 și 15, rotunjire la afișare | 2 |
| `grouping` | Boolean, separă cifrele întregi în grupe de trei de la dreapta | true |
| `decimalSeparator`, `groupSeparator` | Câte un caracter imprimabil, diferit de o cifră | Din localizare |
| `trimTrailingZeros` | Boolean, elimină zerourile fracționare finale și separatorul rămas singur | false |
| `minimumIntegerDigits` | Întreg între 1 și 1000, completare cu zerouri înainte de grupare | 1 |
| `zeroText` | Șir sau null | null |
| `negativeStyle` | `minus`, `parentheses`, `trailingMinus` | `minus` |
| `prefix`, `suffix` | Șiruri adăugate în exteriorul valorii cu unitate, înainte de aplicarea semnului | Șiruri goale |

Separatorii expliciți trebuie să fie diferiți. Dacă gruparea este activă,
separatorii rezultați după aplicarea localizării trebuie de asemenea să fie diferiți.
Pentru zero exact, `zeroText: null` aplică regulile numerice obișnuite.
Un șir înlocuiește întreaga reprezentare, inclusiv prefixul, sufixul și
unitatea. Șirul gol ascunde zero. O valoare nulă furnizată explicit se
afișează întotdeauna ca text gol.

Pentru `currency`, `currency` este un șir obligatoriu cu textul monedei.
`currencyPosition` acceptă `before` sau `after` (implicit).
`currencySpacing` este boolean și implicit true. Exemplu cu rezultat
`(12 500,50 MDL)` pentru valoarea -12500.5

    "numberFormat": {
        "type": "currency", "currency": "MDL", "negativeStyle": "parentheses",
        "decimalSeparator": ",", "groupSeparator": " "
    }

Pentru `percent`, `multiplyBy100` este boolean și implicit true.
Valoarea 0.2 cu true și valoarea 20 cu false produc același procent.
După număr urmează un spațiu și simbolul procentual din localizare.

#### Date, ore și valori logice

`pattern` este o mască Qt, șir nevid interpretat prin `QLocale::toString`.
Numele lunilor și zilelor urmează localizarea efectivă. Ora se păstrează
în fusul valorii primite.

| Tip | Valori Qt | Mască implicită |
|---|---|---|
| `date` | QDate sau partea de dată din QDateTime | `dd.MM.yyyy` |
| `time` | QTime sau partea de oră din QDateTime | `HH:mm:ss` |
| `datetime` | QDateTime | `dd.MM.yyyy HH:mm:ss` |

Pentru `boolean`, șirurile `trueText` și `falseText` au valorile implicite
`"true"` și `"false"`. Se acceptă și șiruri goale.

    "numberFormat": {"type": "boolean", "trueText": "Da", "falseText": "Nu"}

#### Formate individuale în șabloane

Obiectul `parameters` este obligatoriu pentru `type: "template"`.
Cheile sunt numele exacte ale parametrilor, fără paranteze pătrate sau
sfârșituri de rând. Numele nu pot fi goale sau formate numai din spații.
Fiecare valoare poate fi `null` sau un format individual. Imbricarea
unui alt format `template` este interzisă.

    {
        "text": "Factura nr. [Number] din [Date], suma [Total]",
        "parameter": "",
        "template": true,
        "numberFormat": {
            "type": "template",
            "locale": "ro_MD",
            "parameters": {
                "Number": {"type": "number", "decimals": 0, "grouping": false, "minimumIntegerDigits": 6},
                "Date": {"type": "date", "pattern": "dd.MM.yyyy"},
                "Total": {"type": "currency", "currency": "MDL", "decimalSeparator": ",", "groupSeparator": " "}
            }
        }
    }

Pentru valorile 125, data de 16 decembrie 2026 și 12500.5, reprezentarea
este `Factura nr. 000125 din 16.12.2026, suma 12 500,50 MDL`.
Un parametru furnizat fără format individual folosește conversia automată.
Un marcaj fără valoare rămâne vizibil. Textul static rămâne literal.

Șirurile precum `"000125"` nu se convertesc automat în numere sau date.
La incompatibilitate, formatorul semnalează o eroare și păstrează
reprezentarea textuală a valorii. La încărcare și salvare se validează
structura formatului, independent de valorile furnizate la generare.

### 6.12. Culorile celulei

Câmpurile opționale textColor și backgroundColor definesc independent
culoarea textului și a fundalului. Fiecare culoare este un șir RGB opac
de forma `#RRGGBB`, cu exact șase cifre hexazecimale. Sunt acceptate
litere mari și mici. Editorul scrie culorile noi cu majuscule.

    "textColor": "#1565C0",
    "backgroundColor": "#FFF3CD"

Un câmp absent sau null păstrează afișarea implicită. Valorile null se
păstrează la citire și salvare. Revenirea la culoarea implicită elimină
doar câmpul cu o culoare explicită. Culorile se aplică celulei, inclusiv
după substituția parametrilor. Culoarea explicită a textului are prioritate
față de evidențierea parametrilor în editor. Bordurile rămân independente.

## 7. fonts

Colecția fonturilor utilizate în document.

Exemplu:

    "fonts": [
        {
            "family": "Arial",
            "size": 9.0,
            "bold": true,
            "italic": false,
            "underline": false
        }
    ]

Proprietăți:

| Proprietate | Tip     | Descriere          |
|-------------|---------|--------------------|
| family      | string  | Familia fontului   |
| size        | number  | Dimensiunea        |
| bold        | boolean | Aldin              |
| italic      | boolean | Cursiv             |
| underline   | boolean | Subliniat          |

Dimensiunea `fonts[].size` este exprimată în puncte (pt).
Rapoartele noi pornesc cu Arial, 10 pt, și o grilă de 30 × 10.

Dimensiunile fracționare trebuie păstrate.

Exemplu: 8.3, 9.8, 11.3.

Editorul utilizează QFont::setPointSizeF(). Zoomul se aplică numai la afișare.

Indexul fontului trebuie să rămână stabil.

La reorganizarea colecției fonts trebuie
actualizate toate referințele din cells.

## 8. areas

Regiunile denumite ale documentului.

Analogic cu Именованные области din 1C.

Exemplu:

    "areas": {
        "Header": [0, 15],
        "TableHeader": [16, 16],
        "Row": [17, 17],
        "TableTotal": [21, 21],
        "Footer": [24, 30],
        "FacsimileFooter": [34, 44]
    }

Cheia reprezintă denumirea regiunii.

Valoarea conține doi indici:

    [firstRow, lastRow]

Intervalul este inclusiv.

Regiunea [0, 15] conține 16 rânduri.

Regiunea [17, 17] conține un singur rând.

Denumirile regiunilor sunt dinamice.

Motorul nu trebuie să depindă de denumiri
predefinite precum Header sau Footer.

Regiunile pot fi utilizate independent
și repetate în documentul generat.

Ordinea generării este determinată de aplicație,
nu de ordinea cheilor obiectului areas.

### 8.1. columnAreas

Obiect opțional cu regiuni denumite pe coloane, de exemplu
`"columnAreas": {"Zile": [2, 32], "Total": [33, 33]}`.

Fiecare nume nevid identifică un interval de doi indici întregi,
cu `0 <= primaColoană <= ultimaColoană < columns.size()`.
Ambele capete sunt incluse. Intervalele se pot suprapune.
Un nume poate exista independent în `areas` și în `columnAreas`.

Inserarea înaintea primei coloane deplasează regiunea, iar inserarea
în interior o extinde. Ștergerea ultimei coloane rămase dintr-o
regiune elimină definiția ei. Operațiile pe rânduri o păstrează.
Obiectul absent rămâne absent până la crearea unei regiuni pe coloane.
Obiectul gol `{}` este valid.

### 8.2. areaSettings

Obiect opțional. Fiecare cheie trebuie să existe în `areas`. Regiunile din
`columnAreas` au un spațiu de nume independent.

    "areaSettings": {
        "TableHeader": {"repeatOnEachPage": true, "keepTogether": true},
        "Footer": {"repeatOnEachPage": false, "keepTogether": true}
    }

Ambele proprietăți sunt booleene și au valoarea implicită false.
`repeatOnEachPage` păstrează regiunea întreagă la prima apariție și
o repetă în partea de sus a paginilor următoare, în ordinea rândurilor.
Rândurile comune mai multor regiuni repetate apar o singură dată.
`keepTogether` interzice o întrerupere în interiorul regiunii.
Intervalele suprapuse protejate se tratează ca un bloc.

Redenumirea mută proprietățile, iar ștergerea definiției sau a tuturor
rândurilor elimină intrarea corespunzătoare. Instanțele generate preiau
proprietățile sub numele lor din rezultat. Cheile necunoscute se păstrează.

Paginarea folosește geometria rezultată după substituție, în mm.
Dacă lățimea depășește spațiul disponibil la scara manuală, se creează
pagini suplimentare pe coloane, de la stânga la dreapta, apoi de sus în jos.
Celulele unite și imaginile nu se taie. Un bloc indivizibil prea mare sau
o regiune repetată care taie o celulă unită ori o imagine produce o eroare
de paginare. Documentul continuu și fișierul nu se modifică.

## 9. images

Colecția imaginilor poziționate în document.

Exemplu:

    {
        "name": "Logo",
        "row": 1,
        "col": 7,
        "rowSpan": 4,
        "colSpan": 4
    }

Proprietăți:

| Proprietate | Tip     |
|-------------|---------|
| name        | string  |
| row         | integer |
| col         | integer |
| rowSpan     | integer |
| colSpan     | integer |

Poziția imaginii este definită prin celule.

Exemple de denumiri:

- Logo
- DirectorSignature
- ChiefAccountantSignature
- Stamp

Imaginile pot fi suprapuse peste celule
și peste alte imagini.

Documentul de referință nu conține datele binare
ale imaginilor.

Sursa efectivă a imaginilor trebuie furnizată
printr-un mecanism separat.

Interpretarea propusă:

    name -> QImage

Regulile de scalare, transparență, poziționare
și ordinea desenării trebuie documentate separat.

## 10. page

Setările paginii se aplică documentului continuu. Exemplu cu valorile implicite:

    "page": {
        "paperSize": "A4",
        "orientation": "portrait",
        "width": 210,
        "height": 297,
        "margins": {"left": 15, "right": 15, "top": 10, "bottom": 10},
        "scale": 100,
        "fitToWidth": false
    }

Obiectul `page` este obligatoriu. Un obiect gol sau cu proprietăți omise
folosește valorile implicite fără a le scrie la simpla încărcare și salvare.
Proprietățile necunoscute din `page` și `margins` se păstrează.

Formatele portret în mm sunt A3 (297 × 420), A4 (210 × 297),
A5 (148 × 210), A6 (105 × 148) și Letter (215,9 × 279,4).
Orientarea este `portrait` sau `landscape`. Pentru formatele standard,
dimensiunile se deduc din format și orientare dacă lipsesc. În modul
landscape se inversează lățimea și înălțimea. Valorile explicite trebuie
să corespundă formatului orientat. Pentru `custom`, ambele dimensiuni
orientate sunt obligatorii și pozitive.

Marginile sunt numere nenegative în mm. Sumele marginilor opuse
trebuie să lase o suprafață imprimabilă de lățime și înălțime pozitive.
`scale` este un procent pozitiv, independent de zoom. Limita orizontală
în coordonatele machetei este (width − left − right) × 100 / scale.
Când `fitToWidth` este true, întreaga lățime a documentului se încadrează
pe lățimea imprimabilă, iar procentul manual se păstrează pentru reutilizare.
Dialogul paginii bifează singur `fitToWidth` când schimbarea orientării face ca
un document care încăpea în lățime să nu mai încapă.
`fitToPage`, `centerHorizontally` și `centerVertically` sunt proprietăți
booleene opționale, cu valoarea implicită `false`. Când `fitToPage` este
`true`, conținutul se scalează proporțional ca să încapă pe o singură pagină,
între margini și între antetul și subsolul paginii. Această opțiune are
prioritate față de `fitToWidth` și scara manuală, fără să le schimbe valorile.
Opțiunile de centrare aliniază conținutul pe axele alese în spațiul
disponibil pe fiecare pagină, fără a muta antetul sau subsolul.
Riglele măsoară documentul în mm pornind de la prima celulă.
Aceste setări nu introduc întreruperi de pagină.

### 10.1. Antetul și subsolul paginii

Obiectele opționale `page.header` și `page.footer` sunt independente de
regiunile denumite ale machetei. Exemplu de configurare în `page`:

    "header": {
        "enabled": true, "height": 10, "font": 0,
        "left": "[Organization]", "center": "[DocumentName]", "right": "[Date]"
    },
    "footer": {
        "enabled": true, "height": 10, "font": 0,
        "left": "[User]", "center": "Pagina [Page] din [Pages]", "right": "[Time]"
    }

În lipsa setărilor, ambele zone sunt dezactivate, cu înălțimea de 10 mm.
Textele implicite sunt goale, cu excepția centrului subsolului din exemplu.
`enabled` este boolean, `height` este un număr pozitiv în mm, iar `left`,
`center` și `right` sunt șiruri. Marcajele între paranteze drepte se păstrează
literal în previzualizarea din dialog. Motorul de paginare rezolvă separat `[Page]` (de la 1), `[Pages]`,
`[Date]` și `[Time]` pentru fiecare pagină, folosind aceeași dată și oră
pentru întregul calcul. Celelalte marcaje provin din parametrii furnizați.
Marcajele fără valori rămân vizibile.
`font` este un indice întreg valid în `fonts`, de la zero. Dacă lipsește,
se folosește primul font disponibil sau fontul implicit al editorului
când lista este goală. Nu se adaugă fonturi în machetă pentru previzualizare.

Zonele active ocupă spațiu în interiorul marginilor. Înălțimea rămasă
pentru tabel trebuie să fie pozitivă. Dezactivarea păstrează conținutul.
Proprietățile necunoscute din ambele obiecte se păstrează.

## 11. Dimensiunile documentului

Documentul de referință conține:

- 43 elemente în rows;
- 11 elemente în columns;
- 69 obiecte în cells;
- 5 fonturi;
- 4 imagini;
- 6 regiuni denumite.

Există însă referințe către rândurile 43 și 44
care nu sunt declarate explicit în rows.

Exemple:

    "FacsimileFooter": [34, 44]

    {
        "name": "Stamp",
        "row": 35,
        "rowSpan": 10
    }

Trebuie confirmat dacă rows reprezintă:

1. Numărul total de rânduri.
2. Numai rândurile cu proprietăți explicite.

Până la confirmare, încărcarea trebuie să
raporteze această neconcordanță fără modificarea
silențioasă a documentului.

## 12. Validarea documentului

Verifică:

- sintaxa JSON;
- tipurile proprietăților;
- indicii negativi;
- pozițiile duplicate;
- referințele către fonturi;
- limitele regiunilor;
- dimensiunile celulelor unite;
- suprapunerea celulelor unite;
- poziționarea imaginilor.

Separă erorile critice de avertismente.

Nu pierde datele originale în timpul validării.

## 13. Compatibilitatea

Designerul trebuie să păstreze:

- proprietățile necunoscute;
- valorile null;
- valorile numerice originale;
- proprietățile opționale;
- ordinea elementelor din arrays;
- denumirile parametrilor;
- caracterele Unicode;
- caracterele newline.

Operația Load -> Save fără editare trebuie să
păstreze echivalența semantică a documentului.

Nu este obligatorie păstrarea identică a
spațiilor, indentării sau ordinii cheilor JSON.

## 14. Extinderea formatului

Proprietățile noi trebuie să fie opționale
atunci când este posibil.

Nu redenumi proprietățile existente.

Nu modifica semnificația proprietăților existente.

Orice modificare incompatibilă necesită:

- o versiune nouă a formatului;
- o procedură de migrare;
- teste de compatibilitate;
- aprobarea utilizatorului.

## 15. Aspecte care necesită confirmare

- Semnificația font = -1.
- Numărul efectiv de rânduri.
- Comportamentul parametrilor nedefiniți.
- Regulile de desenare a imaginilor.

Codex nu trebuie să inventeze aceste reguli.
