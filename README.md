# VISTA - Visual Intelligence State-Tree Architecture

<p align="left">
  <img src="https://img.shields.io/badge/status-Work_in_Progress-yellow.svg" alt="Work in Progress">
  <img src="https://img.shields.io/badge/ROS_2-Jazzy-blue" alt="ROS 2 Jazzy">
  <a href="LICENSE">
    <img src="https://img.shields.io/badge/License-Apache_2.0-blue.svg" alt="License: Apache 2.0">
  </a>
  <!-- Uncomment these once you have GitHub Actions set up -->
  <!-- 
  <a href="https://github.com/Andrea-Ricciardi-99/VISTA/actions/workflows/build.yml">
    <img src="https://github.com/Andrea-Ricciardi-99/VISTA/actions/workflows/build.yml/badge.svg" alt="Build Status">
  </a>
  <a href="https://github.com/Andrea-Ricciardi-99/VISTA/actions/workflows/lint.yml">
    <img src="https://github.com/Andrea-Ricciardi-99/VISTA/actions/workflows/lint.yml/badge.svg" alt="Linting Status">
  </a>
  -->
</p>

**A ROS2 framework for bridging on-device Vision-Language Model perception with reactive Behavior Tree control.**

VISTA is a robotics middleware framework designed for edge deployment. It uses a local Vision-Language Model (VLM) for high-level scene understanding and a C++ Behavior Tree (BT) for safe, real-time decision-making. The two systems are decoupled, communicating asynchronously to ensure the robot's controller is never blocked by the slow inference speed of the large model.

---
## Key Features

-   **🧠 VLM-Powered Perception**: Utilizes a local Gemma-4 Vision-Language Model via `llama.cpp` for advanced, prompt-based scene analysis, providing structured JSON output.

-   **⚡ Fast & Safe Control**: Employs a C++ Behavior Tree (`BehaviorTree.CPP v4`) for deterministic, real-time robot control logic with a clear, priority-based execution flow.

-   **🔌 Decoupled Two-Loop Architecture**: A "slow" perception loop (~2-5 Hz) provides state estimates to a "fast" control loop (~50 Hz), preventing the VLM from directly triggering actions and ensuring continuous robot reactivity.

-   **🧩 Composable ROS2 Components**: Built with a modern, component-based ROS2 architecture where all nodes run in a single container for highly efficient, intra-process communication.

-   **🌐 Offline-First Operation**: Designed to run entirely on-device without requiring any internet connection or cloud APIs.

-   **⚙️ Prompt-Based Configuration**: The robot's core mission and perception logic can be radically altered by changing the `system_prompt` in a YAML file, with no code changes required.

---

## Architecture: The Decoupled VLM/BT Loop

VISTA consists of two core, asynchronous subsystems: a **slow perception loop** and a **fast control loop**. This design ensures that the real-time controller is never blocked waiting for the VLM's slow inference, making the system both intelligent and reactive.

```
 +------------------------+      +-----------------------+
 |   Camera Image Topic   |----->|  GemmaPerceptionNode  | (Slow Loop, ~2-5 Hz)
 | (/image_raw)           |      | (ROS2 Component)      |
 +------------------------+      +-----------------------+
                                           |
                                           | 1. Encode JPEG & Prompt
                                           | 2. HTTP POST Request
                                           v
                                 +---------------------+
                                 |   llama.cpp Server  |
                                 | (localhost:8080)    |
                                 +---------------------+
                                           |
                                           | 3. JSON Response
                                           v
 +------------------------+      +-----------------------+
 |   /vlm_data Topic      |<-----|  GemmaPerceptionNode  |
 | (vista/msg/VLMData)    |      | (Parses & Publishes)  |
 +------------------------+      +-----------------------+
             |
             | 4. Subscription Update
             v
 +-------------------------+      +-----------------------+
 | BehaviorTree Blackboard |<-----|  BehaviorTreeNode     | (Fast Loop, ~50 Hz)
 |(Internal BT::Blackboard)|      | (ROS2 Component)      |
 +-------------------------+      +-----------------------+
                                           |
                                           | 5. Tree Ticks @ 50 Hz
                                           v
                                 +---------------------+
                                 |    Robot Actions    |
                                 | (Recovery, Pursue,  |
                                 |  Default)           |
                                 +---------------------+
```

### The Behavior Tree Decision Logic

The heart of the `BehaviorTreeNode` is its tree structure, which defines how decisions are made. The root of our tree is a **`<Fallback>`** node (also known as a Selector or Priority node). It executes its children in order from top to bottom and stops as soon as one succeeds.

This creates a clear priority-based decision system:
```
<Fallback>
  ├─ 1. (High Priority) Hazard Sequence
  ├─ 2. (Medium Priority) Target Sequence
  └─ 3. (Low Priority) Default Behavior
```
-   **Hazard Response (High Priority)**: Checks if `hazard_level >= 2`. If true, it runs the `RecoveryBehavior` and stops, ignoring all lower-priority branches.
-   **Target Pursuit (Medium Priority)**: If there is no hazard, this branch checks if `target_visible == true`. If so, it runs the `PursueTarget` action.
-   **Default Behavior (Low Priority)**: If there is no hazard and no visible target, this final branch runs the `DefaultBehavior` (e.g., explore, wait).

---
## Prerequisites

### System Requirements
- Ubuntu 24.04 (recommended)
- ROS2 Jazzy
- C++17 capable compiler

### Inference Server & Model Setup
This project requires a local `llama.cpp` server running the Gemma-4 model.

#### 1. Build `llama.cpp` from Source
It is recommended to build `llama.cpp` with CUDA support for hardware acceleration.

```bash
git clone https://github.com/ggml-org/llama.cpp
cd llama.cpp
cmake -B build -DGGML_CUDA=ON -DBUILD_SHARED_LIBS=OFF -DLLAMA_CURL=ON
cmake --build build --config Release --target llama-cli llama-server llama-mtmd-cli -j4
```
> **Note:** If you get an `unknown model architecture: 'gemma4'` error when running the server, your `llama.cpp` version is too old. Navigate to the `llama.cpp` directory, run `git pull`, and rebuild.

#### 2. Download the Models
Install the HuggingFace CLI to easily download the models:
```bash
curl -LsSf https://hf.co/cli/install.sh | bash
```

Then, run the following commands to download the required GGUF model files. You can change `~/models/gemma-4` to any directory you prefer.

```bash
# Create a directory for your models
mkdir -p ~/models/gemma-4

# Model weights (~4.6 GB)
hf download unsloth/gemma-4-E4B-it-GGUF \
  gemma-4-E4B-it-Q4_K_M.gguf \
  --local-dir ~/models/gemma-4

# Vision projector (~990 MB)
hf download unsloth/gemma-4-E4B-it-GGUF \
  mmproj-F16.gguf \
  --local-dir ~/models/gemma-4
```

---
## Running the System

The easiest way to run the full application stack is by using the provided `tmux` scripts.

#### 1. Configure Paths
Before the first run, you must configure the paths to your `llama.cpp` installation and models.
-   **Edit `tmux/session.yaml`** and set the `LLAMA_SERVER_DIR` variable to the correct path.
-   **Edit `tmux/run_llama_server.sh`** and set the `-m` and `--mmproj` paths to point to your downloaded models.

#### 2. Start the System
Navigate to the `tmux` directory and run the `start.sh` script.
```bash
cd /path/to/your/vista_ws/src/vista/tmux
./start.sh
```
This will start a new `tmux` session with multiple panes, automatically running:
1.  A `zenohd` router (if configured).
2.  The `llama.cpp` server with the correct parameters.
3.  The VISTA ROS2 nodes via `ros2 launch vista vista.launch.py`.

#### 3. Stop the System
To shut down all processes cleanly, run the `kill.sh` script from another terminal.
```bash
cd /path/to/your/vista_ws/src/vista/tmux
./kill.sh
```

---
## ROS2 API & Configuration

### Topics & Messages
-   **Published Topic**: `/vlm_data` (`vista/msg/VLMData`) - Carries the structured perception data from the VLM.
-   **Subscribed Topic**: `/image_raw` (`sensor_msgs/msg/Image`) - The camera feed. This is configurable in the params file.

### Configuration
All key parameters are located in `config/vista_params.yaml`. This file allows you to configure topic names, server details, and timeouts without changing the code. The most important parameter is the `system_prompt`, which instructs the VLM on how to perform its analysis.

---
## License and Acknowledgments

This project is licensed under the Apache License, Version 2.0. See the [LICENSE](LICENSE) file for details.

### Component Licenses & Citations

VISTA integrates several key open-source components.

-   **Gemma 4**
    -   **License**: Apache 2.0
    -   **Citation**: The Gemma models were developed by Google. For more information, please visit the [Gemma project page](https://ai.google.dev/gemma).
    -   **Model Used**: [unsloth/gemma-4-E4B-it-GGUF](https://huggingface.co/unsloth/gemma-4-E4B-it-GGUF)

-   **BehaviorTree.CPP**
    -   **Author**: Michele Colledanchise
    -   **License**: MIT License
    -   **Repository**: [https://github.com/BehaviorTree/BehaviorTree.CPP](https://github.com/BehaviorTree/BehaviorTree.CPP)
    -   A copy of the MIT license is included in `src/third_party/behaviortree_cpp/LICENSE.md`.

-   **llama.cpp**
    -   **License**: MIT License
    -   **Repository**: [https://github.com/ggml-org/llama.cpp](https://github.com/ggml-org/llama.cpp)
