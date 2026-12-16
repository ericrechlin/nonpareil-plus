# libxml2 source in the Nonpareil+ source archive

This directory in the source ZIP contains the libxml2 2.12.10 library from
[GNOME's release archive](https://download.gnome.org/sources/libxml2/2.12/libxml2-2.12.10.tar.xz).
See `Copyright` and the notices in the source files. The retained upstream
files are unmodified.

The archive includes the library sources and headers declared by the upstream
CMake build, the private headers, the Windows resource, and the configuration
inputs used to build the library. It omits upstream documentation, example
programs, test suites and expected results, fuzzing data, bindings, command-line
programs, and files for the Autotools and other standalone builds. CMake reads
`configure.ac` for the upstream version. Nonpareil+ disables the optional Trio
implementation.

CMake uses this copy when `NP_FETCH_XML` is enabled and the library is present
here. A Git checkout contains this note and downloads the same verified
upstream release when that option is enabled.
