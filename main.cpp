#include <iostream>
#include <vector>
#include <string>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cctype>
#include <map>

using namespace std;

// ANSI Terminal Colors for Visual Pipeline Grid
const string RESET  = "\033[0m";
const string BOLD   = "\033[1m";
const string BLUE   = "\033[1;34m"; // IF
const string CYAN   = "\033[1;36m"; // ID
const string YELLOW = "\033[1;33m"; // EX
const string MAGENTA= "\033[1;35m"; // MEM
const string GREEN  = "\033[1;32m"; // WB
const string RED    = "\033[1;31m"; // STALL / HAZARD

enum class HazardMode { IDEAL = 1, STALL = 2, FORWARDING = 3 };

struct Instruction {
    int id = -1;
    string raw;
    string op;
    int rd = -1, rs1 = -1, rs2 = -1, imm = 0;
};

struct PipeSlot {
    bool valid = false;
    Instruction inst;
    int val1 = 0, val2 = 0, aluRes = 0, memVal = 0;
};

// Helper: Parse register token like "R1" -> 1
int parseReg(string tok) {
    tok.erase(remove(tok.begin(), tok.end(), ','), tok.end());
    if (tok.size() >= 2 && (tok[0] == 'R' || tok[0] == 'r')) {
        int r = stoi(tok.substr(1));
        if (r >= 0 && r < 8) return r;
    }
    return -1;
}

// Helper: Parse assembly lines into Instruction structs
vector<Instruction> parseProgram(const vector<string>& lines) {
    vector<Instruction> prog;
    int id = 0;
    for (string line : lines) {
        size_t comment = line.find('#');
        if (comment != string::npos) line = line.substr(0, comment);
        stringstream ss(line);
        string op;
        if (!(ss >> op)) continue;

        transform(op.begin(), op.end(), op.begin(), ::toupper);
        Instruction ins;
        ins.id = id++;
        ins.raw = line;
        ins.op = op;

        string a, b, c;
        if (op == "ADD" || op == "SUB" || op == "MUL") {
            ss >> a >> b >> c;
            ins.rd = parseReg(a);
            ins.rs1 = parseReg(b);
            ins.rs2 = parseReg(c);
        } else if (op == "ADDI") {
            ss >> a >> b >> c;
            ins.rd = parseReg(a);
            ins.rs1 = parseReg(b);
            ins.imm = stoi(c);
        } else if (op == "LW" || op == "SW") {
            ss >> a >> b; // Format: LW R1, 0(R0)
            size_t lp = b.find('('), rp = b.find(')');
            if (lp != string::npos && rp != string::npos) {
                ins.imm = stoi(b.substr(0, lp));
                ins.rs1 = parseReg(b.substr(lp + 1, rp - lp - 1));
            }
            if (op == "LW") ins.rd = parseReg(a);
            else ins.rs2 = parseReg(a); // SW reads register to store
        }
        prog.push_back(ins);
    }
    return prog;
}

string colorStage(const string& st) {
    if (st == "IF")    return BLUE    + "  IF  " + RESET;
    if (st == "ID")    return CYAN    + "  ID  " + RESET;
    if (st == "EX")    return YELLOW  + "  EX  " + RESET;
    if (st == "MEM")   return MAGENTA + " MEM  " + RESET;
    if (st == "WB")    return GREEN   + "  WB  " + RESET;
    if (st == "STALL") return RED     + "STALL " + RESET;
    return "  .   ";
}

void runSimulator(const vector<Instruction>& prog, HazardMode mode, bool stepMode) {
    if (prog.empty()) return;

    // Initial Register File (R0 is hardwired to 0) & 16-word Data Memory
    vector<int> regs = {0, 0, 10, 5, 4, 2, 8, 1};
    vector<int> mem(16, 0);
    mem[0] = 42; mem[1] = 99; mem[2] = 15;

    PipeSlot IF, ID, EX, MEM, WB;
    size_t pc = 0;
    IF = {true, prog[pc++]};

    int cycle = 0, stallCount = 0;
    bool stalledPrev = false;
    map<int, map<int, string>> grid; // grid[inst_id][cycle] = stage
    vector<string> eventLog;

    while ((pc < prog.size() || IF.valid || ID.valid || EX.valid || MEM.valid || WB.valid) && cycle < 60) {
        cycle++;
        vector<string> cycleEvents;

        // 1. WB Stage (writes in first half of clock cycle)
        if (WB.valid && WB.inst.rd > 0) {
            int val = (WB.inst.op == "LW") ? WB.memVal : WB.aluRes;
            regs[WB.inst.rd] = val;
        }

        // 2. MEM Stage
        if (MEM.valid) {
            if (MEM.inst.op == "LW") {
                int idx = max(0, (MEM.aluRes / 4) % 16);
                MEM.memVal = mem[idx];
            } else if (MEM.inst.op == "SW") {
                int idx = max(0, (MEM.aluRes / 4) % 16);
                mem[idx] = MEM.val2;
            }
        }

        // 3. EX Stage (with Operand Forwarding if enabled)
        if (EX.valid) {
            int op1 = EX.val1, op2 = EX.val2;
            if (mode == HazardMode::FORWARDING) {
                bool fwd1FromMem = false, fwd2FromMem = false;
                // EX -> EX Forwarding (from MEM latch, non-LW)
                if (MEM.valid && MEM.inst.rd > 0 && MEM.inst.op != "LW") {
                    if (EX.inst.rs1 == MEM.inst.rd) {
                        op1 = MEM.aluRes; fwd1FromMem = true;
                        cycleEvents.push_back(GREEN + "CC" + to_string(cycle) + ": EX->EX Forward R" + to_string(MEM.inst.rd) + " = " + to_string(op1) + RESET);
                    }
                    if (EX.inst.rs2 == MEM.inst.rd) {
                        op2 = MEM.aluRes; fwd2FromMem = true;
                        cycleEvents.push_back(GREEN + "CC" + to_string(cycle) + ": EX->EX Forward R" + to_string(MEM.inst.rd) + " = " + to_string(op2) + RESET);
                    }
                }
                // MEM -> EX Forwarding (from WB latch)
                if (WB.valid && WB.inst.rd > 0) {
                    int wbVal = (WB.inst.op == "LW") ? WB.memVal : WB.aluRes;
                    if (EX.inst.rs1 == WB.inst.rd && !fwd1FromMem) {
                        op1 = wbVal;
                        cycleEvents.push_back(GREEN + "CC" + to_string(cycle) + ": MEM->EX Forward R" + to_string(WB.inst.rd) + " = " + to_string(op1) + RESET);
                    }
                    if (EX.inst.rs2 == WB.inst.rd && !fwd2FromMem) {
                        op2 = wbVal;
                        cycleEvents.push_back(GREEN + "CC" + to_string(cycle) + ": MEM->EX Forward R" + to_string(WB.inst.rd) + " = " + to_string(op2) + RESET);
                    }
                }
            }

            if (EX.inst.op == "ADD") EX.aluRes = op1 + op2;
            else if (EX.inst.op == "SUB") EX.aluRes = op1 - op2;
            else if (EX.inst.op == "MUL") EX.aluRes = op1 * op2;
            else if (EX.inst.op == "ADDI" || EX.inst.op == "LW" || EX.inst.op == "SW") EX.aluRes = op1 + EX.inst.imm;
            EX.val2 = op2; // preserve forwarded store value for SW
        }

        // 4. ID Stage (reads registers in second half of cycle)
        if (ID.valid) {
            ID.val1 = (ID.inst.rs1 >= 0) ? regs[ID.inst.rs1] : 0;
            ID.val2 = (ID.inst.rs2 >= 0) ? regs[ID.inst.rs2] : 0;
        }

        // 5. Hazard Detection
        bool stall = false;
        if (ID.valid) {
            auto dependsOn = [&](int reg) {
                return reg > 0 && (ID.inst.rs1 == reg || ID.inst.rs2 == reg);
            };

            if (mode == HazardMode::IDEAL) {
                if ((EX.valid && dependsOn(EX.inst.rd)) || (MEM.valid && dependsOn(MEM.inst.rd))) {
                    cycleEvents.push_back(RED + "CC" + to_string(cycle) + ": RAW Hazard on [" + ID.inst.raw + "] (Unresolved in Ideal Mode)" + RESET);
                }
            } else if (mode == HazardMode::STALL) {
                if ((EX.valid && dependsOn(EX.inst.rd)) || (MEM.valid && dependsOn(MEM.inst.rd))) {
                    stall = true;
                    cycleEvents.push_back(RED + "CC" + to_string(cycle) + ": RAW Hazard -> Stalling [" + ID.inst.raw + "]" + RESET);
                }
            } else if (mode == HazardMode::FORWARDING) {
                if (EX.valid && EX.inst.op == "LW" && dependsOn(EX.inst.rd)) {
                    stall = true;
                    cycleEvents.push_back(RED + "CC" + to_string(cycle) + ": Load-Use Hazard -> 1-Cycle Stall on [" + ID.inst.raw + "]" + RESET);
                }
            }
        }

        // 6. Record current cycle in Space-Time Grid
        if (WB.valid)  grid[WB.inst.id][cycle]  = "WB";
        if (MEM.valid) grid[MEM.inst.id][cycle] = "MEM";
        if (EX.valid)  grid[EX.inst.id][cycle]  = "EX";
        if (ID.valid)  grid[ID.inst.id][cycle]  = stalledPrev ? "STALL" : "ID";
        if (IF.valid)  grid[IF.inst.id][cycle]  = stalledPrev ? "STALL" : "IF";

        for (auto& e : cycleEvents) eventLog.push_back(e);

        if (stepMode) {
            cout << "\n" << BOLD << "=== Clock Cycle " << cycle << " ===" << RESET << "\n";
            cout << "IF : " << (IF.valid  ? IF.inst.raw  : "IDLE") << "\n";
            cout << "ID : " << (ID.valid  ? ID.inst.raw  : "IDLE") << (stall ? RED + " [STALLED]" + RESET : "") << "\n";
            cout << "EX : " << (EX.valid  ? EX.inst.raw  : "BUBBLE/IDLE") << "\n";
            cout << "MEM: " << (MEM.valid ? MEM.inst.raw : "IDLE") << "\n";
            cout << "WB : " << (WB.valid  ? WB.inst.raw  : "IDLE") << "\n";
            for (auto& e : cycleEvents) cout << "  -> " << e << "\n";
            cout << "Press Enter for next cycle...";
            cin.ignore();
        }

        // 7. Advance Pipeline Latches
        WB = MEM;
        MEM = EX;
        if (stall) {
            EX = PipeSlot{}; // Insert bubble
            stallCount++;
            stalledPrev = true;
        } else {
            EX = ID;
            ID = IF;
            if (pc < prog.size()) IF = {true, prog[pc++]};
            else IF = PipeSlot{};
            stalledPrev = false;
        }
    }

    // Print Space-Time Pipeline Grid
    cout << "\n" << BOLD << "================ SPACE-TIME PIPELINE DIAGRAM ================" << RESET << "\n";
    cout << left << setw(22) << "Instruction";
    for (int c = 1; c <= cycle; c++) cout << " CC" << setw(3) << c;
    cout << "\n" << string(22 + cycle * 6, '-') << "\n";

    for (const auto& ins : prog) {
        cout << left << setw(22) << ins.raw.substr(0, 20);
        for (int c = 1; c <= cycle; c++) {
            cout << colorStage(grid[ins.id].count(c) ? grid[ins.id][c] : "");
        }
        cout << "\n";
    }

    // Print Event Log
    if (!eventLog.empty()) {
        cout << "\n" << BOLD << "--- Hazard & Forwarding Log ---" << RESET << "\n";
        for (const auto& e : eventLog) cout << " * " << e << "\n";
    }

    // Print Final Registers & Performance Metrics
    double cpi = (double)cycle / prog.size();
    double speedup = (5.0 * prog.size()) / cycle;

    cout << "\n" << BOLD << "--- Final Register File ---" << RESET << "\n";
    for (int i = 0; i < 8; i++) cout << "R" << i << "=" << regs[i] << "  ";
    cout << "\n\n" << BOLD << "--- Performance Metrics ---" << RESET << "\n";
    cout << "Instructions Executed : " << prog.size() << "\n";
    cout << "Total Clock Cycles    : " << cycle << "\n";
    cout << "Stall Cycles Inserted : " << stallCount << "\n";
    cout << fixed << setprecision(2);
    cout << "CPI (Cycles/Inst)     : " << cpi << "\n";
    cout << "Speedup vs 5-Cycle Non-Pipelined: " << speedup << "x\n";
}

int main() {
    cout << BOLD << "5-Stage RISC Pipeline & Hazard Visualizer (C++17)\n" << RESET;
    cout << "1. Preset: No Hazards (Ideal Throughput)\n";
    cout << "2. Preset: RAW Data Hazard (ADD -> SUB -> ADD)\n";
    cout << "3. Preset: Load-Use Hazard (LW -> ADD -> SW)\n";
    cout << "4. Enter Custom Assembly\nChoice: ";

    int choice; cin >> choice;
    vector<string> lines;

    if (choice == 1) {
        lines = {"ADD R1, R2, R3", "SUB R4, R5, R6", "ADDI R7, R0, 12", "MUL R2, R3, R5"};
    } else if (choice == 2) {
        lines = {"ADD R1, R2, R3", "SUB R4, R1, R5", "ADD R6, R4, R1"};
    } else if (choice == 3) {
        lines = {"LW R1, 0(R0)", "ADD R3, R1, R4", "SW R3, 4(R0)"};
    } else {
        cout << "Enter instructions (type END to finish):\n";
        cin.ignore();
        string l;
        while (getline(cin, l) && l != "END") lines.push_back(l);
    }

    cout << "\nSelect Hazard Mode:\n1. Ideal (Flag Only)\n2. Hazard Detection + Stalling\n3. Operand Forwarding (Bypassing)\nMode: ";
    int m; cin >> m;

    cout << "Step-by-step mode? (1 = Yes, 0 = Full Diagram): ";
    int step; cin >> step;
    cin.ignore();

    auto prog = parseProgram(lines);
    runSimulator(prog, static_cast<HazardMode>(m), step == 1);
    return 0;
}