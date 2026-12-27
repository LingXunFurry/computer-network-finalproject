# NetLab 网络协议可视化仿真

重庆大学计算机网络课程设计项目。H1 和 H2 在任务书给定的拓扑中双向聊天，系统动态展示五层协议封装、路由表更新、逐跳转发和接收端解封装。

项目包括可独立运行的 C++20 仿真核心、命令行演示，以及通过 WebAssembly 调用核心的浏览器工作区。

## 设计文档

- [需求分析与架构](docs/architecture.md) · 课程验收、拓扑及地址规划、模块职责、目录结构
- [协议与路由设计](docs/protocol-design.md) · 五层报文字段取值、教学模型、RIPv2 选路
- [开发路线与测试](docs/roadmap.md) · 阶段验收、故障演示、构建检查和进度

RIPv2 由各路由器独立学习。同一目的网段出现等度量候选时，保留当前有效路由。课程任务书给出的 H1 → A → B → E → H2 是参考场景，经 A、C、E 的等价路径同样可以通过验收。故障演示从实际通信路径中挑选一条路由器间链路断开。

## 运行 CLI

需要 CMake 3.20 或更新版本、Ninja 和支持 C++20 的编译器。首次配置测试时，CMake 会查找 Catch2 3.8.1，未找到时下载该版本源码。Windows 下若使用 MinGW，把其编译器和运行时目录加入 PATH，再使用 Ninja 生成器。

~~~sh
cmake -S . -B build-native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-native --parallel
ctest --test-dir build-native --output-on-failure
./build-native/netlab_cli
~~~

Windows PowerShell 对应的运行命令是 `.\build-native\netlab_cli.exe`。CLI 会演示双向聊天，从实际路径挑选一条路由器间链路断开，再演示重新收敛和恢复链路。

## 运行浏览器工作区

需要 Emscripten SDK 4.0.15 和 Node.js 24。按 SDK 安装文档激活 Emscripten 环境。Windows 使用命令提示符运行 `emsdk_env.bat`，macOS 或 Linux 在当前 shell 中加载 `emsdk_env.sh`。[Emscripten 安装说明](https://emscripten.org/docs/getting_started/downloads.html)

在仓库根目录执行以下命令，再打开 Vite 打印的本地地址。CMake 将 `netlab.mjs` 和 `netlab.wasm` 写入 `frontend/public/wasm/`。

~~~sh
emcmake cmake -S . -B build-wasm -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build-wasm --parallel
npm --prefix frontend ci
npm --prefix frontend run dev
~~~

生产构建使用 `npm --prefix frontend run build`，输出在 `frontend/dist/`。使用 `npm --prefix frontend run preview` 在本地预览，或用静态 HTTP 服务提供该目录。通过的 GitHub Actions 运行也会提供 `netlab-web` 构建产物。

## 演示步骤

1. 打开路由表查看任一台路由器的初始直连项，然后点击「推进 8 秒」让 RIP 通告交换。
2. 在 H1 输入「您好，CQUer」并发送。用「播放」逐步观看，或用「单步」看某个事件。切换到 H2 核对收到的内容并回复。
3. 在「事件日志」筛选「逐跳转发」。打开任一事件，对照转发前后的 TTL、IP 首部校验和和 Ethernet FCS。点击字段会高亮其对应字节。
4. 点击「断开路径链路」，再推进虚拟时间。观察路由表变化，从 H1 发送一条新消息，核对新路径和送达状态。随后恢复所选链路并检查当前最优路由。

若中断期间发送的消息暂时无法到达，终端会显示「等待重传」。恢复可达路由并推进虚拟时间后，TCP 用原序号重传未确认的消息，后续消息按发送顺序继续送达。可在「事件日志」中查看 TCP 重传和确认。

## 自动化测试

原生测试由 Catch2 和 CTest 管理，覆盖协议向量、路由和完整通信。浏览器测试使用 Vite 的生产构建和 WASM。

~~~sh
npm --prefix frontend run typecheck
npm --prefix frontend test
npm --prefix frontend run build
cd frontend
npx playwright install chromium
npm run test:e2e
~~~
