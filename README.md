# 5-Stage RISC Pipeline & Hazard Visualizer (C++17)

A zero-dependency, cycle-accurate **5-stage RISC processor pipeline simulator** built in **C++17** for the **Processor Architecture & System Design (PASD) Lab**. It parses MIPS/RISC-V style assembly instructions and renders an ANSI color-coded space-time pipeline diagram, live register file updates, hazard/forwarding logs, and performance metrics (**CPI** and **Speedup**) directly in the terminal.

---

## Features

- **5-Stage RISC Datapath:** Simulates `IF → ID → EX → MEM → WB` with synchronous rising-edge latch updates.
- **3 Hazard-Handling Modes:**
  1. **Ideal (Flag Only):** Executes without stalling and flags unresolved RAW data hazards.
  2. **Hazard Detection + Stalling:** Automatically inserts `STALL` (bubble) cycles to resolve RAW dependencies.
  3. **Operand Forwarding (Bypassing):** Implements `EX → EX` and `MEM → EX` forwarding paths and handles the unavoidable 1-cycle **Load-Use** stall.
- **Interactive Execution:** Supports both **Step-by-Step** (clock-cycle by clock-cycle) and **Full Space-Time Diagram** modes.
- **Built-in Presets & Custom Input:** Includes 3 ready-to-run viva presets plus custom assembly input.
- **Live Architecture Metrics:** Calculates Total Clock Cycles, Stall Cycles, **CPI**, and **Speedup** vs. a 5-cycle non-pipelined processor.

---

## Supported Instruction Set

| Opcode | Format | Description |
| :--- | :--- | :--- |
| `ADD` | `ADD Rd, Rs1, Rs2` | `Rd = Rs1 + Rs2` |
| `SUB` | `SUB Rd, Rs1, Rs2` | `Rd = Rs1 - Rs2` |
| `MUL` | `MUL Rd, Rs1, Rs2` | `Rd = Rs1 * Rs2` |
| `ADDI` | `ADDI Rd, Rs1, imm` | `Rd = Rs1 + imm` |
| `LW` | `LW Rd, offset(Rs1)` | Load word from `Memory[(Rs1 + offset) / 4]` into `Rd` |
| `SW` | `SW Rs2, offset(Rs1)` | Store `Rs2` into `Memory[(Rs1 + offset) / 4]` |
| `NOP` | `NOP` | No operation (pipeline bubble) |

*Registers:* `R0`–`R7` (`R0` is hardwired to `0`).  
*Initial State:* `R2=10, R3=5, R4=4, R5=2, R6=8, R7=1` and `Memory[0]=42, Memory[1]=99, Memory[2]=15`.

---

## Quick Start

### Prerequisites
- Any C++17-compatible compiler (`g++` via MinGW/MSYS2 on Windows, GCC on Linux, or Clang on macOS).

### Compile & Run

**Windows (PowerShell / CMD):**
```powershell
g++ -std=c++17 -O2 main.cpp -o pipeline.exe
.\pipeline.exe
