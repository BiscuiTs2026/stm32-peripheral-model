# F103 裸机项目模板

模板构建一个在 Keysking F103C8 板上闪烁蓝色 LED 的程序。应用目标自行选择启动文件、系统时钟源文件和链接脚本，并通过 `add_subdirectory()` 引入 `pm`。

```sh
cmake -S examples/03_project_template -B build-template -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=/absolute/path/stm32-peripheral-model/cmake/arm-gcc-toolchain.cmake
cmake --build build-template
```

烧录 `build-template/pm_template.bin`。将本目录复制到自己的工程后，用 `PM_SOURCE_DIR` 指向库，用 `APP_STARTUP`、`APP_LINKER_SCRIPT` 和 `APP_SYSTEM_SOURCE` 选择应用的启动文件和内存布局。自定义板级目录的生成与检查见 [板级资源生成](../../docs/03-boardgen.md)。
