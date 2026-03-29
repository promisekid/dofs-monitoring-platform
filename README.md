# DOFS Monitoring Platform

一个基于 `C++20 / Qt / MySQL` 实现的分布式光纤传感监测与预警平台示例项目。项目围绕“设备数据接入、实时信号处理、事件与告警生成、桌面端展示、历史持久化”这条完整软件链路展开，并在热点计算模块上补充了 `SIMD / CUDA` 优化实验。

## 项目简介

这个项目模拟的是结构健康监测与分布式光纤传感场景中的软件系统层能力，而不是单纯的界面演示或 CRUD 管理系统。  
系统前端使用设备模拟器持续发送多通道传感数据，服务端完成协议解析、校验、实时指标计算和异常判定，再通过 `HTTP` 向桌面端提供设备状态、波形、事件和告警信息，同时支持将历史结果持久化到 `MySQL`。

整体目标是把一个偏工业监测的软件工程链路做完整，包括：

- 数据接入与协议设计
- 实时处理与异常检测
- 上位机展示与参数调整
- 持久化与历史查询
- 自动化测试与性能优化

## 核心能力

- 自定义二进制协议与 `CRC32` 校验
- 多通道设备模拟器与 `TCP` 接入服务
- 实时 `peak / RMS / energy` 指标计算与阈值型异常检测
- 健康状态、指标、设备、事件、告警、波形、配置更新等 `HTTP` 接口
- 基于 `Qt Widgets` 的桌面监测工作台
- `memory / mysql` 双存储后端
- 单元测试、集成测试与 benchmark 工具链
- 热点指标计算模块的 `scalar / SIMD / CUDA` 三路实现与性能对比

## 系统结构

```mermaid
flowchart LR
  SIM["device_simulator"] --> TCP["ingest_server"]
  TCP --> PROTO["protocol"]
  PROTO --> PROC["signal_processor"]
  PROC --> STORE["storage"]
  STORE --> API["http_api"]
  API --> QT["app_desktop"]
```

### 链路说明

1. `device_simulator` 负责生成多通道传感数据并发送到服务端。
2. `ingest_server` 负责建立 TCP 接入、帧重组、协议解析和校验。
3. `signal_processor` 负责归一化、指标计算、事件检测和告警判定。
4. `storage` 负责实时缓存与可选的 MySQL 持久化。
5. `http_api` 统一提供状态查询、波形查询和配置更新能力。
6. `app_desktop` 负责展示设备状态、真实波形、最近事件和告警信息。

## 目录说明

- `src/ingest_server`：TCP 接入、处理调度、HTTP API
- `src/device_simulator`：信号生成与数据发送
- `src/signal_processor`：归一化、指标计算、事件检测、告警逻辑
- `src/storage`：内存缓存、MySQL 持久化、JSON 序列化
- `src/app_desktop`：Qt 桌面端与 shell fallback
- `tests`：单元测试、集成测试、性能测试
- `database/mysql_schema.sql`：数据库表结构

## 构建

默认构建：

```powershell
.\scripts\bootstrap.ps1
```

Qt 版本：

```powershell
.\scripts\bootstrap.ps1 -EnableQtDesktop
```

Qt + CUDA 版本：

```powershell
.\scripts\bootstrap.ps1 -EnableQtDesktop -EnableCuda
```

也可以使用 CMake preset：

```powershell
cmake --preset windows-debug
cmake --build --preset build-debug
ctest --preset test-debug

cmake --preset windows-debug-qt
cmake --build --preset build-debug-qt
ctest --preset test-debug-qt

cmake --preset windows-debug-qt-cuda
cmake --build --preset build-debug-qt-cuda
ctest --preset test-debug-qt-cuda
```

## 快速运行

```powershell
.\build\qt-debug\src\ingest_server\dofs_ingest_server.exe --store-backend memory
.\build\qt-debug\src\device_simulator\dofs_device_simulator.exe --frames 80
.\build\qt-debug\src\app_desktop\dofs_app_desktop.exe
```

## MySQL 后端

启用 MySQL 持久化时，可按下面的方式启动服务端：

```powershell
.\build\qt-debug\src\ingest_server\dofs_ingest_server.exe `
  --store-backend mysql `
  --mysql-host 127.0.0.1 `
  --mysql-port 3306 `
  --mysql-database dofs_monitoring `
  --mysql-user your_user `
  --mysql-password your_password `
  --mysql-client-dll "C:\path\to\libmysql.dll"
```

数据库表结构见：

```text
database/mysql_schema.sql
```

## HTTP 接口

- `GET /health`
- `GET /metrics`
- `GET /devices`
- `GET /events`
- `GET /alarms`
- `GET /waveform?device_id=DEV-001&channel=1&limit=512`
- `POST /config`

## 样例数据与性能测试

生成样例输入：

```powershell
python .\scripts\generate_signal_csv.py --output .\assets\sample_signal.csv --rows 4096
```

运行 benchmark：

```powershell
.\build\debug\tests\performance\dofs_pipeline_benchmark.exe
```
