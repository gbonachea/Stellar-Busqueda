# Stellar Búsqueda

Aplicación de escritorio para buscar archivos y carpetas en Linux usando lenguaje natural, filtros y vista previa.

<img width="1585" height="992" alt="Stellar Busqueda" src="https://github.com/user-attachments/assets/eef91b91-7009-4f66-99e0-270ee5ecf8fa" />


## Características

- Búsqueda por nombre, frases entre comillas y contenido de archivos de texto.
- Filtros por tipo, extensión, carpeta y fecha de modificación.
- Categorías rápidas: todos, imágenes, documentos, vídeos, audio, carpetas y otros.
- Índice local SQLite para acelerar búsquedas repetidas.
- Vista previa de imágenes y archivos de texto.
- Interfaz Qt Widgets con tema oscuro.
- Compatible con Wayland y X11.

## Tecnologías

- C++20
- Qt 6 Widgets
- SQLite 3
- CMake

## Requisitos

Para compilar desde el código fuente:

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-wayland libsqlite3-dev
```

## Compilar

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

El ejecutable queda en:

```bash
build/stellarbusqueda
```

## Ejecutar

```bash
./build/stellarbusqueda
```

## Paquete Debian

El proyecto incluye un paquete `.deb` que declara sus dependencias para que se instalen automáticamente.

Instalación:

```bash
sudo apt install "./dist/stellarbusqueda_2.0.0_amd64.deb"
```

## Integración con el escritorio

Para registrar el lanzador con el icono de la aplicación:

```bash
./scripts/install-desktop.sh
```

## Notas

- La búsqueda por contenido funciona con archivos de texto compatibles.
- Los PDF y DOCX se pueden encontrar por nombre, pero su contenido no se indexa ni se busca internamente.
- La primera búsqueda puede tardar más porque crea el índice local; las siguientes consultas reutilizan ese índice.
