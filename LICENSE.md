# CatChess V3.1-pro 权重与可执行文件许可 / Weight & Binary Terms

Copyright (c) 2026 kevion2026

## 1. 模型权重与内嵌权重的二进制（Pikafish NNUE-License）

本发布中的模型权重文件 `v31pro_weights.bin`、`sparse_tree_v3pro32x460_weights.h` 及其衍生版本，以及内嵌上述权重的 `CatChess-V3.1-pro.exe`、`CatChess-V3.1-pro-windows-x64.zip`，沿用 **Pikafish 权重条款（NNUE-License）**：

1. **仅限合法用途**；任何超出合法范围的使用（例如网络对弈作弊）后果由使用者自行承担。
2. **未经许可，不得用于商业用途**（Pikafish 官方列明的个人与机构除外，见 <https://pikafish.org/list.html>）。

The model weights `v31pro_weights.bin`, `sparse_tree_v3pro32x460_weights.h`, their derivatives, and the executable / ZIP package that embeds them (`CatChess-V3.1-pro.exe` / `CatChess-V3.1-pro-windows-x64.zip`) are subject to the Pikafish weight terms (NNUE-License):

1. **For lawful use only**; any consequences of use beyond the legal scope (e.g. online cheating) shall be borne by the user.
2. **No commercial use without permission** (except for the individuals and organizations listed by Pikafish at <https://pikafish.org/list.html>).

在有权授权的范围内，允许为合法、非商业用途下载、使用、复制、修改和再分发上述权重及其衍生版本。再分发时须保留本说明、来源声明及适用的上游条款。商业用途须事先取得相关权利人的许可。

To the extent the publisher holds the relevant rights, you may download, use, copy, modify and redistribute the weights and their derivatives for lawful, non-commercial purposes. Redistribution must retain these terms, the provenance statement and any applicable upstream terms. Commercial use requires prior permission from the relevant rights holders.

上游权重条款原文 / Upstream weight terms: [PIKAFISH-NNUE-LICENSE.md](PIKAFISH-NNUE-LICENSE.md)

## 2. 引擎搜索代码（GNU GPL v3）

`CatChess-V3.1-pro.exe` 的搜索、走法生成与规则核心衍生自 CatChess C++ 引擎代码；其上游包含 Pikafish / Stockfish 系 GPL-3.0 代码。该可执行文件中的程序代码部分按 **GNU General Public License version 3** 分发，完整条款见 [GPL-3.0.txt](GPL-3.0.txt)。该 GPL-3.0 授权不改变也不扩展第 1 节所述模型权重所适用的 Pikafish NNUE-License 条款（尤其是不含商业用途许可）。

The search / move-generation portions of `CatChess-V3.1-pro.exe` are derived from CatChess C++ engine code, whose upstream includes GPL-3.0 code from the Pikafish / Stockfish family. The program code in the executable is distributed under the **GNU General Public License version 3**; see [GPL-3.0.txt](GPL-3.0.txt). This GPL-3.0 grant does not alter or expand the Pikafish NNUE-License that governs the model weights in Section 1 (in particular, it grants no commercial-use permission for the weights).

## 3. 数据来源声明 / Training data provenance

本模型的部分训练标签来自对 **Pikafish（皮卡鱼）** 的蒸馏与对弈采样，并在前序 CatChess 数据与训练管线基础上训练：

- Pikafish 引擎：`Pikafish-Windows-x86-64-universal.exe`，SHA-256 `0d57d64c212e78f96cba9e5e4f140d8872f8faa42ea631a27ab6c5db08509da3`
- Pikafish 权重：`pikafish.nnue`，SHA-256 `7d13d73569a9b571ba0eb20cf1596247bc2a42738967e61afef6482b231e900e`
- 新增风格平衡数据：64,000 个局面，Pikafish 固定 12,000 节点标注，4× 对称扩充为 256,000 行
- 基础数据与此前 CatChess / V3 数据管线中包含皮卡鱼蒸馏和 Pikafish 对弈标签；V3-pro 初始化自 CatChess V3 权重
- 上游仓库：<https://github.com/official-pikafish/Pikafish>
- 公开棋谱（历史 V3 训练管线）：Chinese Chess Practical Dataset (CCPD), <https://github.com/Yvonne761/Chinese-Chess-Practical-Dataset>, License CC BY 4.0, Copyright (c) 2026 Yu-Han Tseng；详见 [CCPD-ATTRIBUTION.txt](CCPD-ATTRIBUTION.txt)。

A portion of the training labels was distilled from Pikafish evaluations and self-play games against Pikafish, building on earlier CatChess/V3 training data. Public positions from the V3 lineage also come from CCPD under CC BY 4.0. Redistribution of this model and its weights must retain this provenance statement and the applicable upstream terms.

## 4. V3.1-pro 静态权重来源补充说明

本发布版的 32×460 静态价值网络**直接使用 CatChess V3-pro 发布版的同一静态权重**（文件 `v31pro_weights.bin` 与 V3-pro 仓库的 `v3pro_weights.bin` 字节完全相同，SHA-256 为 `2fc08b3322300aeff253ba355f805487127f78c66383a880c02bfdf7776fabe0`），未在 V3.1-pro 阶段替换为其他重训静态权重。因此 V3-pro 的全部权重数据来源、Pikafish NNUE-License 与 CCPD 署名条款原样适用于本发布版。本版改动位于搜索投票、根排序/豁免、规则回避一致性与 UCI 协议/工程代码层。V3-pro 上游仓库：<https://github.com/kevion2026/CatChess-V3-pro-sparse-activation>。
