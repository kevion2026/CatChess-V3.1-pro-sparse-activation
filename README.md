# CatChess V3.1-pro

CatChess V3.1-pro 是面向中国象棋（Xiangqi）的稀疏激活树 UCI 引擎，基于 **CatChess V3-pro 的 32×460 静态价值网络**（同一份静态权重），在 Lazy SMP 多线程根投票一致性、根 LMR 豁免绑定、对手威胁预判（SEE 交换净值）与长将/长捉规则一致性、UCI 协议完整性和引擎裁判测试可靠性方面做了系统修复。

- 权重内嵌，Windows x64 解压即用；UCI 名称：`CatChess-V3.1-pro`
- 默认线程：`8`（命令行 `--threads 1..8` 可调；本版对局验证采用 `--threads 2`，4 物理核机器建议 `--threads 2`）
- 共享置换表：256 MB
- 平台：Windows x64

> **重要诚实声明**：本版本尚未达到“对 V3-pro 得分率 80%”的研发目标，也尚未通过大样本正式测试证明全面强于 V3-pro 发布版。V3-pro 发布版仍是经过更充分验证的稳定基线。本仓库提供本阶段修复后的可复现构建、自包含源码与诚实测试记录，供研究与评测使用。

> 本项目仅用于中国象棋引擎研究、离线分析与合法的人机/引擎测试用途；请勿用于任何违反平台规则的在线对弈作弊行为。

## 相对 V3-pro 的主要变化

1. **多线程根投票配对修复（`V31_VOTE_FIX2`）**：每个搜索 worker 在根搜索结束时输出配对好的 `v31root` 记录（`move/score/depth`），投票解析不再把“未完成迭代的半成品着法”与上一轮 `info depth` 的分数/深度错误拼接，也不再因 `pv != move` 把分数清零；投票以 worker 支持度为主、合理深度与分数为辅。
2. **根 LMR 豁免按走法绑定**：豁免标记绑定到具体走法本身而非 `moves[]` 槽位下标，消除迭代加深过程中交换根着法顺序导致的豁免错配（对所有构建统一生效，保证开关正交）。
3. **对手威胁预判（V9）交换净值修正**：`forkGainFor` 纳入炮（原枚举边界漏掉了炮），并将威胁收益改为攻击方吃子走法的真实 SEE 交换净收益（原实现错误地减去己方防守子价值）。
4. **长将/长捉判定规则统一**：修正引擎根节点回避中兵向后攻击、兵方向判定不全与士/象/王九宫河界限制问题，并统一“被捉子是否有根”的攻击几何判定，使引擎内部回避与标准裁判口径一致。
5. **UCI 协议与时间管理完善**：
   - 支持 **`stop`**（使用跨线程原子停止标志，搜索立即中止并返回当前最佳走法）；`go infinite` 不再写死 30 秒。
   - 搜索期间 `isready` 非阻塞立即回复 `readyok`；非搜索时 `isready` 作为 FIFO 栅栏排在 `position` 之后回复，保证状态同步。
   - `position ... moves` 遇到非法走法**原子回滚**到原局面与历史，并输出 `positionerror <move>`，避免部分应用造成引擎与外部界面棋盘分叉。
   - 纯节点搜索 `go nodes N` 的时间参数语义不再受 `V31_PLAN` 宏有无影响。
6. **根规划重排与几何输入契约**：长规划头输入几何与训练时导出几何逐元素一致（实测差 0.000000）；根规划重排拆为正交构建宏 `V31_PLAN_ROOT_REORDER`（本发布版开启）。

## 快速开始

### 直接运行（Windows）

```powershell
.\CatChess-V3.1-pro.exe --threads 2
# 或使用默认 8 线程
.\CatChess-V3.1-pro.exe
```

### UCI 调用示例

```text
uci
isready
position startpos moves h2e2 h9g7
go movetime 1000
quit
```

握手回复中的 `id name` 为 `CatChess-V3.1-pro`。权重已内嵌，无需配置 EvalFile。

### 支持的 UCI 命令

| 命令 | 说明 |
|---|---|
| `uci` / `isready` | 握手 / 就绪检查（搜索中也能立即返回 `readyok`） |
| `position startpos [moves ...]` | 设置初始局面并应用着法 |
| `position fen <fen> [moves ...]` | 设置 FEN 局面（非法走法原子回滚并报 `positionerror`） |
| `ucinewgame` | 清空共享置换表与历史表，开始新对局 |
| `go movetime <ms>` | 限时搜索（毫秒） |
| `go depth <n>` | 固定深度搜索 |
| `go nodes <n>` | 固定节点数搜索 |
| `go infinite` + `stop` | 无限搜索，收到 `stop` 后输出最佳着法停止 |
| `perft <n>` | 走法生成正确性测试 |
| `quit` | 退出引擎（搜索中也会先干净停止搜索再退出） |

### 命令行参数

| 参数 | 默认 | 说明 |
|---|---|---|
| `--threads <1..8>` | `8` | Lazy SMP 搜索线程数；本发布版评测配置使用 `--threads 2` |

## 模型规格

| 项目 | 数值 |
|---|---:|
| 叶专家 | 32（8 棋子数桶 × 4 材料子叶，每次 top-1 激活） |
| 单叶隐藏层 | main 280 + geo 180（460） |
| 总参数 | 4,643,648 |
| 单次激活头参数 | 133,960 |
| 静态权重文件 | `v31pro_weights.bin`（8,709,140 字节，与 V3-pro 静态权重相同） |
| 静态权重 SHA-256 | `2fc08b3322300aeff253ba355f805487127f78c66383a880c02bfdf7776fabe0` |
| 可执行文件大小 | 21,806,080 字节 |
| 可执行文件 SHA-256 | `6e1c8693fe64a596934207ecb9190d23f939057194b2094e2682210513f0210c` |

## 评测摘要（诚实口径）

### 标准回归（`scripts/verify_v31_engine.py --strict`，全部通过）

- `perft(3) = 79666`，`perft(4) = 3290240`（均正确）
- 一步杀：**25 / 25**
- 61 题避错（1 线程固定 50,000 节点确定性口径，消除多线程墙钟调度波动）：**46 / 61**（与 V3-pro 同口径测得的 49/61 接近；严格复合口径 `pikaAvoidStrict` 36/61）
- 与 V3-pro 发布版静态评估对拍：87 局面 `maxAbsCp = 0`
- 峰值进程内存：约 **299.76 MiB**（低于 350 MiB 门禁）
- 完整构建清单：`CatChess-V3.1-pro.exe.manifest.json`（源码文件哈希、宏列表、权重哈希、编译器版本、git commit 全记录）

### 干净对局小样本筛查（新修复裁判、不超订、`--jobs 1`、双方 `--threads 2`、每步 100 ms）

旧裁判器此前把兵过河方向写反且允许兵向后攻击，导致引擎内部规则回避与外部裁判判输规则不一致。本仓库发布版使用修复后的裁判器重测所有对比，因此**下表数字与旧版报告里的 60.42%/64.58% 不可直接比较**。以下均为 24 局（12 pairs）小样本，置信区间宽：

| 对局 | 开局集 | B 胜/和/负 | B 得分率 | 95% CI |
|---|---|---:|---:|---|
| V3-pro 发布版 (A) vs 旧 `CatChess-V3.1-pro-votefix` (B，历史存档引擎) | setA | 4/11/9 | **39.58%** | [0.25, 0.5417] |
| V3-pro 发布版 (A) vs **本发布版 `CatChess-V3.1-pro` (B)** | setA | 9/9/6 | **56.25%** | [0.375, 0.75] |
| V3-pro 发布版 (A) vs 干净基线 `m_clean`（NoPlan+VOTE_CLEAN，B） | setA | 7/8/9 | **45.83%** | [0.2917, 0.625] |
| V3-pro 发布版 (A) vs 实验 `m_clean_cyc`（B，循环估值宏） | setB | 7/8/9 | **45.83%** | [0.2917, 0.6042] |
| `m_clean` (A) vs 加根规划重排 (B，内部单变量) | setA | 5/12/7 | **45.83%** | [0.3542, 0.5833] |
| `m_clean` (A) vs 加循环估值宏 (B，内部单变量) | setA | 11/8/5 | **62.5%** | [0.5, 0.75] |

关键事实：同一旧引擎 `votefix` 在旧裁判下曾测 64.58%，换新裁判后只有 39.58%；本发布版在同一新裁判下拿到 56.25%（9胜9和6负），点估计高于旧候选，但置信区间跨 50%，仍需更大样本验证。完整评测棋谱、配对差统计与构建命令见 [BENCHMARKS.md](BENCHMARKS.md) 和 `match/` 目录。

## 仓库文件说明

| 文件 / 目录 | 说明 |
|---|---|
| `CatChess-V3.1-pro.exe` | Windows x64 引擎（权重内嵌） |
| `CatChess-V3.1-pro-windows-x64.zip` | Windows 发布压缩包（含 exe、权重、README、许可证） |
| `v31pro_weights.bin` / `v31pro_weights.json` | 32×460 静态权重二进制与架构/验证报告 |
| `CatChess-V3.1-pro.exe.manifest.json` | 本次发布二进制完整构建清单（可追溯宏与源码哈希） |
| `BENCHMARKS.md` | 测试方法、全部指标、对局表与复现命令 |
| `verify_strict.json`、`match/` | 严格门禁输出与干净对局完整记录 JSON |
| `cpp/`、`vendor/geolite/` | 编译本发布版所需的完整自包含 C++ 源码（满足 GPL 对应源码提供） |
| `scripts/`、`train/`、`tests/` | 构建脚本、验证/比赛脚本与测试用例 |
| `LICENSE.md`、`PIKAFISH-NNUE-LICENSE.md`、`GPL-3.0.txt`、`CCPD-ATTRIBUTION.txt` | 许可证与上游条款/署名文件 |

## 从源码构建（可选）

本仓库附带的源码目录与发布二进制使用完全相同的源文件与编译宏。需要支持 AVX2/FMA 及本机 `-march=native` 指令集的 C++17 编译器（构建机使用 w64devkit GCC 16.2.0）。

```powershell
# 使用 PATH 中的 g++，或显式指定 -Gxx <g++.exe 路径>
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build_release.ps1
```

构建输出在 `build/release/CatChess-V3.1-pro-local.exe`，旁边自动生成 `.manifest.json`。编译后验证：

```powershell
python scripts\verify_v31_engine.py build\release\CatChess-V3.1-pro-local.exe build\release\verify.json --threads 2 --tactics --baseline ..\CatChess-V3-pro-release\CatChess-V3-pro.exe --strict
```

## 运行环境

- Windows 10/11 x64
- 本发布二进制使用构建机 `-march=native` 编译（本机支持 AVX-512）。如果目标 CPU 不支持对应指令集，请使用上面的命令在本机重新编译源码。

## 许可协议

- **模型权重与内嵌权重的二进制**：沿用 **Pikafish 权重条款（NNUE-License）** —— **仅限合法用途，未经许可不得用于商业用途**。详见 [LICENSE.md](LICENSE.md) 与 [PIKAFISH-NNUE-LICENSE.md](PIKAFISH-NNUE-LICENSE.md)。
- **引擎搜索代码**：按 **GNU GPL v3** 分发（完整源码见本仓库 `cpp/` 与 `vendor/geolite/`），详见 [GPL-3.0.txt](GPL-3.0.txt)。该授权不改变权重的 Pikafish NNUE-License。
- 使用本仓库权重或二进制即表示同意上述条款；再分发时必须保留来源声明与许可证全文。

## 数据来源与致谢

- [Pikafish（皮卡鱼）](https://github.com/official-pikafish/Pikafish)：教师引擎与蒸馏标签来源；静态价值网络权重体系源自 Pikafish NNUE 条款覆盖体系
- [CatChess V3-pro](https://github.com/kevion2026/CatChess-V3-pro-sparse-activation)：本版直接沿用其 32×460 静态价值网络与训练数据体系
- [Chinese Chess Practical Dataset (CCPD)](https://github.com/Yvonne761/Chinese-Chess-Practical-Dataset)：公开棋谱数据（CC BY 4.0）
- CatChess / GeoLite 引擎与数据管线的前序工作
