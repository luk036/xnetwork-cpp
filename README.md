[![Actions Status](https://github.com/luk036/xnetwork-cpp/workflows/MacOS/badge.svg)](https://github.com/luk036/xnetwork-cpp/actions)
[![Actions Status](https://github.com/luk036/xnetwork-cpp/workflows/Windows/badge.svg)](https://github.com/luk036/xnetwork-cpp/actions)
[![Actions Status](https://github.com/luk036/xnetwork-cpp/workflows/Ubuntu/badge.svg)](https://github.com/luk036/xnetwork-cpp/actions)
[![Actions Status](https://github.com/luk036/xnetwork-cpp/workflows/Install/badge.svg)](https://github.com/luk036/xnetwork-cpp/actions)
[![codecov](https://codecov.io/gh/luk036/xnetwork-cpp/branch/master/graph/badge.svg)](https://codecov.io/gh/luk036/xnetwork-cpp)

<p align="center">
  <img src="https://repository-images.githubusercontent.com/254842585/4dfa7580-7ffb-11ea-99d0-46b8fe2f4170" height="175" width="auto" />
</p>

# xnetwork-cpp

A **NetworkX-inspired** modern C++ graph library for network analysis and graph algorithms.

## ⭐ Why xnetwork-cpp?

- **20 GitHub stars** - our most popular algorithm library
- **High performance** - C++ implementation for speed-critical applications
- **Installable** - CMake package with `find_package(XNetwork)`
- **Modern CMake** - easy to build and install
- **Cross-platform** - tested on macOS, Windows, and Ubuntu

## ✨ Features

- Undirected (`Graph`/`SimpleGraph`) and directed (`DiGraphS`) graph containers
- Primal-dual covering algorithms (vertex cover, cycle cover, odd-cycle cover)
- Randomized vertex cover (single- and multi-threaded)
- Planar MAX-CUT (Hadlock) and Metric TSP (Christofides + 2-opt)
- Test-case graph generators
- Installable CMake package with `find_package(XNetwork)`

## Quick Start

```cpp
#include <cstddef>

#include <xnetwork/classes/graph.hpp>

int main() {
    // Create a simple graph with 5 nodes
    xnetwork::SimpleGraph G(5);
    G.add_edge(0, 1);
    G.add_edge(1, 2);
    G.add_edge(2, 3);
    G.add_edge(3, 4);

    const auto edges = G.edges();
    const auto degree = G.degree(0);
    return static_cast<int>(edges.size() + degree);
}
```

## Installation

```bash
# Clone and build
git clone https://github.com/luk036/xnetwork-cpp
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --install build

# Or use CPM in your CMakeLists.txt
CPMAddPackage("gh:luk036/xnetwork-cpp@1.0")
```

## 📊 Performance

Compared to Python NetworkX, xnetwork-cpp provides:

- **10-100x faster** for graph traversal algorithms
- **Lower memory overhead** for large graphs
- **Better cache locality** for iterative algorithms

## Usage

### Adjust the template to your needs

- Use this repo [as a template](https://help.github.com/en/github/creating-cloning-and-archiving-repositories/creating-a-repository-from-a-template).
- Replace all occurrences of "XNetwork" in the relevant CMakeLists.txt with the name of your project
  - Capitalization matters here: `XNetwork` means the name of the project, while `xnetwork` is used in file names.
  - Remember to rename the `include/xnetwork` directory to use your project's lowercase name and update all relevant `#include`s accordingly.
- Replace the source files with your own
- For header-only libraries: see the comments in [CMakeLists.txt](CMakeLists.txt)
- Add [your project's codecov token](https://docs.codecov.io/docs/quick-start) to your project's github secrets under `CODECOV_TOKEN`
- Happy coding!

Eventually, you can remove any unused files, such as the standalone directory or irrelevant github workflows for your project.
Feel free to replace the License with one suited for your project.

To cleanly separate the library and subproject code, the outer `CMakeList.txt` only defines the library itself while the tests and other subprojects are self-contained in their own directories.
During development it is usually convenient to [build all subprojects at once](#build-everything-at-once).

### Build and run the standalone target

Use the following command from the project's root directory to build and run the executable target.

```bash
cmake -B build
cmake --build build
./build/XNetwork --help
```

### Build and run test suite

Use the following commands from the project's root directory to run the test suite.

```bash
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure

# or simply call the executable:
./build/XNetworkTests
```

To collect code coverage information, run CMake with the `-DXNETWORK_ENABLE_COVERAGE=1` option.

### Build with xmake

An equivalent `xmake.lua` is provided for the [xmake](https://xmake.io) build system.
It expects the [py2cpp](https://github.com/luk036/py2cpp) checkout as a sibling directory (`../py2cpp`).

```bash
xmake f -m release -y              # configure
xmake -y                          # build library + tests
xmake test -v                     # run the doctest suite

xmake f -m release -y --tests=n   # configure without tests
xmake f -m release -y --native=y  # tune release builds for the host CPU

xmake install -o staging          # install headers, library, CMake package files
```

`--native=y` enables `-march=native` / `/arch:AVX2` for release builds; it is off
by default so that artifacts stay portable.

### Run clang-format

Use the following commands from the project's root directory to check and fix C++ and CMake source style.
This requires _clang-format_, _cmake-format_ and _pyyaml_ to be installed on the current system.

```bash
cmake -B build

# view changes
cmake --build build --target format

# apply changes
cmake --build build --target fix-format
```

See [Format.cmake](https://github.com/TheLartians/Format.cmake) for details.
These dependencies can be easily installed using pip.

```bash
pip install clang-format==18.1.2 cmake_format==0.6.13 pyyaml
```

### Build the documentation

The documentation is automatically built and [published](https://thelartians.github.io/ModernCppStarter) whenever a [GitHub Release](https://help.github.com/en/github/administering-a-repository/managing-releases-in-a-repository) is created.
To manually build documentation, call the following command.

```bash
cmake -B build -DXNETWORK_BUILD_DOCS=ON
cmake --build build --target GenerateDocs
# view the docs
open build/doxygen/html/index.html
```

To build the documentation locally, you will need Doxygen and Graphviz installed on your system.

### Build everything at once {#build-everything-at-once}

A single build configuration from the project root builds the library, tests and standalone together.
This is useful during development, as it exposes all targets to your IDE and avoids redundant builds of the library.

```bash
cmake -B build
cmake --build build

# run tests
./build/XNetworkTests
# format code
cmake --build build --target fix-format
# run standalone
./build/XNetwork --help
# build docs (requires -DXNETWORK_BUILD_DOCS=ON at configure time)
cmake --build build --target GenerateDocs
```

### Static analysis

clang-tidy can be enabled by configuring CMake with `-DXNETWORK_ENABLE_CLANG_TIDY=ON` and building the `clang-tidy` target.
It analyzes the public headers using the checks configured in `.clang-tidy`.

```bash
cmake -B build -DXNETWORK_ENABLE_CLANG_TIDY=ON
cmake --build build --target clang-tidy
```

## ❓ FAQ

> Can I use this for header-only libraries?

Yes, however you will need to change the library type to an `INTERFACE` library as documented in the [CMakeLists.txt](CMakeLists.txt).
See [here](https://github.com/TheLartians/StaticTypeInfo) for an example header-only library based on the template.

> I don't need a standalone target / documentation. How can I get rid of it?

Simply remove the standalone / documentation directory and according github workflow file.

> Can I build the standalone and tests at the same time? / How can I tell my IDE about all subprojects?

To keep the template modular, all subprojects derived from the library have been separated into their own CMake modules.
This approach makes it trivial for third-party projects to re-use the projects library code.
To allow IDEs to see the full scope of the project, the template includes the `all` directory that will create a single build for all subprojects.
Use this as the main directory for best IDE support.

> I see you are using `GLOB` to add source files in CMakeLists.txt. Isn't that evil?

Glob is considered bad because any changes to the source file structure [might not be automatically caught](https://cmake.org/cmake/help/latest/command/file.html#filesystem) by CMake's builders and you will need to manually invoke CMake on changes.
I personally prefer the `GLOB` solution for its simplicity, but feel free to change it to explicitly listing sources.

> I want create additional targets that depend on my library. Should I modify the main CMakeLists to include them?

Avoid including derived projects from the libraries CMakeLists (even though it is a common sight in the C++ world), as this effectively inverts the dependency tree and makes the build system hard to reason about.
Instead, create a new directory or project with a CMakeLists that adds the library as a dependency (e.g. like the [standalone](standalone/CMakeLists.txt) directory).
Depending type it might make sense move these components into a separate repositories and reference a specific commit or version of the library.
This has the advantage that individual libraries and components can be improved and updated independently.

> You recommend to add external dependencies using CPM.cmake. Will this force users of my library to use CPM.cmake as well?

[CPM.cmake](https://github.com/TheLartians/CPM.cmake) should be invisible to library users as it's a self-contained CMake Script.
If problems do arise, users can always opt-out by defining the CMake or env variable [`CPM_USE_LOCAL_PACKAGES`](https://github.com/cpm-cmake/CPM.cmake#options), which will override all calls to `CPMAddPackage` with the according `find_package` call.
This should also enable users to use the project with their favorite external C++ dependency manager, such as vcpkg or Conan.

> Can I configure and build my project offline?

No internet connection is required for building the project, however when using CPM missing dependencies are downloaded at configure time.
To avoid redundant downloads, it's highly recommended to set a CPM.cmake cache directory, e.g.: `export CPM_SOURCE_CACHE=$HOME/.cache/CPM`.
This will enable shallow clones and allow offline configurations dependencies are already available in the cache.

> Can I use CPack to create a package installer for my project?

As there are a lot of possible options and configurations, this is not (yet) in the scope of this template. See the [CPack documentation](https://cmake.org/cmake/help/latest/module/CPack.html) for more information on setting up CPack installers.

> This is too much, I just want to play with C++ code and test some libraries.

Perhaps the [MiniCppStarter](https://github.com/TheLartians/MiniCppStarter) is something for you!

## Related Projects

### Parallel Implementations

- [**algorithm-polyglot**](https://github.com/luk036/algorithm-polyglot) - Meta-repo documenting the polyglot algorithm strategy

### Graph Libraries

- [**digraphx-rs**](https://github.com/luk036/digraphx-rs) - Rust implementation of directed graph algorithms
- [**netoptim-cpp**](https://github.com/luk036/netoptim-cpp) - Network optimization algorithms in C++
- [**xnetwork (Python)**](https://github.com/luk036/xnetwork) - Original Python NetworkX wrapper

### Related Libraries

- [**py2cpp**](https://github.com/luk036/py2cpp) - Python-like C++ syntax library (used by xnetwork-cpp)

## Star History

[![Star History Chart](https://api.star-history.com/svg?repos=TheLartians/ModernCppStarter,cpp-best-practices/gui_starter_template,filipdutescu/modern-cpp-template&type=Date)](https://star-history.com/#TheLartians/ModernCppStarter&cpp-best-practices/gui_starter_template&filipdutescu/modern-cpp-template&Date)
