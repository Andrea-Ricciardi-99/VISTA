# VISTA — Visual Intelligence State-Tree Architecture

VISTA is a robotics middleware framework that bridges on-device Vision-Language Model (VLM) perception with reactive Behavior Tree (BT) control. It targets edge deployment (NVIDIA Jetson, embedded hardware) with no cloud dependency and no model fine-tuning required.

## Overview

This repository provides a ROS2 implementation of the VISTA framework. It runs a local Gemma-4 model for high-level scene understanding and uses a C++ Behavior Tree for safe, real-time decision-making. The two systems are decoupled, communicating asynchronously over a ROS2 topic.

### 🎯 Key Features

- **🧠 VLM-Powered Perception**: Utilizes a local Gemma-4 Vision-Language Model via `llama.cpp` for advanced scene analysis.
- **⚡ Fast & Safe Control**: Employs a C++ Behavior Tree (`BehaviorTree.CPP v4`) for deterministic, real-time robot control logic.
- **🔌 Decoupled Architecture**: A "slow" perception loop (~2-5 Hz) provides state estimates to a "fast" control loop (~50 Hz), preventing the VLM from directly triggering actions.
- **🧩 Composable ROS2 Nodes**: Built with a modern, component-based ROS2 architecture for performance and efficiency.
- **🌐 Offline-First**: Designed to run entirely on-device, requiring no internet connection or cloud APIs.
- **⚙️ Flexible Configuration**: Key parameters, including the VLM system prompt, are exposed in a central YAML file, allowing easy adaptation to new robot domains without code changes.

## Prerequisites

### System Requirements

- Ubuntu 24.04 (recommended)
- ROS2 Jazzy
- C++17 capable compiler

### Inference Server & Model Setup

This project requires a local `llama.cpp` server running the Gemma-4 model.

#### 1. Build `llama.cpp` from Source

```bash
git clone https://github.com/ggml-org/llama.cpp
cd llama.cpp
cmake -B build -DGGML_CUDA=ON -DBUILD_SHARED_LIBS=OFF -DLLAMA_CURL=ON
cmake --build build --config Release --target llama-cli llama-server llama-mtmd-cli -j4
```
> **Note:** If you get an `unknown model architecture: 'gemma4'` error later, your `llama.cpp` version is too old. Navigate to the `llama.cpp` directory, run `git pull`, and rebuild.

#### 2. Download the Models

Install the HuggingFace CLI: `curl -LsSf https://hf.co/cli/install.sh | bash`

Then download the model and vision projector files:

```bash
# Create a directory for your models
mkdir -p ~/models/gemma-4

# Model weights (~4.6 GB)
hf download unsloth/gemma-4-E4B-it-GGUF 
  gemma-4-E4B-it-Q4_K_M.gguf 
  --local-dir ~/models/gemma-4

# Vision projector (~990 MB)
hf download unsloth/gemma-4-E4B-it-GGUF 
  mmproj-F16.gguf 
  --local-dir ~/models/gemma-4
```

## Installation

1.  Clone this repository into your ROS2 workspace:
    ```bash
    # Example for a workspace named 'vista_ws'
    mkdir -p ~/vista_ws/src
    cd ~/vista_ws/src
    git clone <this-repository-url> vista
    ```

2.  Build the workspace:
    ```bash
    cd ~/vista_ws
    colcon build
    source install/setup.bash
    ```

> **Note on Dependencies:** The `BehaviorTree.CPP` library is included as a vendored dependency in the `src/third_party` directory. The build system will compile and link it automatically. You do not need to install it separately.

## Running the System

#### Step 1: Start the Inference Server

In a new terminal, navigate to your `llama.cpp` directory and run the server with the following command. Adjust model paths if you downloaded them elsewhere.

```bash
./llama-server 
  -m ~/models/gemma-4/gemma-4-E4B-it-Q4_K_M.gguf 
  --mmproj ~/models/gemma-4/mmproj-F16.gguf 
  --no-mmproj-offload 
  --host 0.0.0.0 
  --port 8080 
  -ngl 99 
  -c 2048
```
-   `--no-mmproj-offload`: Keeps the vision encoder on CPU to prevent VRAM overflow on consumer-grade GPUs.
-   `-ngl 99`: Offloads all LLM layers to the GPU.
-   `-c 2048`: Reduces the context window to fit within ~4GB of VRAM.

#### Step 2: Launch the VISTA Nodes

In a separate terminal (after sourcing your workspace), run the VISTA launch file:

```bash
ros2 launch vista vista.launch.py
```
This will start both the `GemmaPerceptionNode` and the `BehaviorTreeNode` in a single, efficient component container.

## ROS2 API

### Nodes

#### `GemmaPerceptionNode`
The "slow loop" node responsible for perception. It subscribes to camera images, sends them to the `llama.cpp` server, parses the JSON response, and publishes the structured data.

-   **Published Topics**:
    -   `/vlm_data` (`vista/msg/VLMData`): The structured output from the VLM.
-   **Subscribed Topics**:
    -   `/image_raw` (`sensor_msgs/msg/Image`): The input camera feed. This can be remapped in the params file.

#### `BehaviorTreeNode`
The "fast loop" node responsible for control. It subscribes to the VLM data, updates its internal blackboard, and "ticks" a Behavior Tree at a high frequency to select and execute actions.

-   **Subscribed Topics**:
    -   `/vlm_data` (`vista/msg/VLMData`): Consumes the perception data to make decisions.
-   **Actions**: The current BT contains stub actions that log to the console:
    -   `RecoveryBehavior`: Triggered when `hazard_level >= 2`.
    -   `PursueTarget`: Triggered when `target_visible == true`.
    -   `DefaultBehavior`: The fallback action.

### Messages

#### `vista/msg/VLMData`
The message used for communication between the perception and control nodes.

-   `string scene_state`: A high-level summary of the scene.
-   `int32 hazard_level`: An integer from 0 (Safe) to 3 (Critical).
-   `bool target_visible`: True if the primary target is visible.
-   `int32[4] target_bbox`: The bounding box `[x1, y1, x2, y2]` of the target.
-   `float32 confidence`: The model's confidence in its assessment (0.0-1.0).
-   `string description`: A natural language description of the scene.

## Configuration

All key parameters are located in `config/vista_params.yaml`.

-   **`gemma_perception_node`**:
    -   `vlm.host`, `vlm.port`: Connection details for the `llama.cpp` server.
    -   `image_topic`: The ROS topic for the input camera image.
    -   `vlm_data_topic`: The ROS topic for publishing VLM data.
    -   `system_prompt`: **(Most Important)** The prompt that instructs the VLM how to analyze the image and what JSON to return. Modifying this is the primary way to adapt VISTA to a new task.

-   **`behavior_tree_node`**:
    -   `vlm_data_topic`: The topic to subscribe to for VLM data (should match the publisher).
    -   `bt_tick_rate`: The frequency (in Hz) at which the Behavior Tree is executed.

## Troubleshooting

-   **Build Fails (Cannot find `cv_bridge.h` or similar)**: Your ROS2 environment is likely not sourced correctly or is incomplete. Ensure you have a full `ros-jazzy-desktop-full` installation and that you have run `source /opt/ros/jazzy/setup.bash`.
-   **`unknown model architecture: 'gemma4'`**: Pull the latest changes for `llama.cpp` and rebuild it.
-   **VRAM Out of Memory**: Ensure you are using the `--no-mmproj-offload` flag when starting the `llama-server`.
-   **No data on `/vlm_data` topic**:
    1.  Verify the `llama-server` is running and not showing errors.
    2.  Check that an image is being published on the `/image_raw` topic (`ros2 topic echo /image_raw`).
    3.  Check the log output of the `gemma_perception_node` for connection errors.
