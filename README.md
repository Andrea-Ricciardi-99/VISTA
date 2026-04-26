# VISTA — Visual Intelligence State-Tree Architecture

**A ROS2 framework for bridging on-device Vision-Language Model perception with reactive Behavior Tree control.**

VISTA is a robotics middleware framework designed for edge deployment. It uses a local Vision-Language Model (VLM) for high-level scene understanding and a C++ Behavior Tree (BT) for safe, real-time decision-making. The two systems are decoupled, communicating asynchronously to ensure the robot's controller is never blocked by the slow inference speed of the large model.

---

## What It Does: The VISTA Architecture

VISTA consists of two core, decoupled subsystems: a **slow perception loop** and a **fast control loop**.

### 1. Slow Loop: VLM-Powered Perception

The `GemmaPerceptionNode` is responsible for understanding the world.
- **Receives Camera Images**: Subscribes to a standard ROS2 image topic.
- **Queries the VLM**: On each new image, it sends the image data along with a configurable text prompt to a local `llama.cpp` server running the Gemma-4 VLM.
- **Publishes Structured Data**: It receives a JSON response from the VLM, parses it, and publishes it as a `vista/msg/VLMData` message to the `/vlm_data` topic.

This process is slow (~2–5 Hz) and depends on the complexity of the scene and the hardware.

### 2. Fast Loop: Behavior Tree Control

The `BehaviorTreeNode` is the robot's real-time "brain".
- **Receives VLM Data**: It subscribes to the `/vlm_data` topic and uses the incoming messages to update its internal state (its "Blackboard").
- **Makes Decisions**: It runs a `BehaviorTree.CPP` tree at a high, constant frequency (e.g., 50 Hz). On every "tick," the tree evaluates the latest data from the blackboard and chooses an action.

This ensures the robot is always reactive and making decisions based on the most recent information it has, even if a new perception result hasn't arrived yet.

---

## The Behavior Tree Decision Logic

The heart of the `BehaviorTreeNode` is its tree structure, which defines how decisions are made. The root of our tree is a **`<Fallback>`** node.

A `<Fallback>` node (also known as a "Selector" or "Priority" node) tries to execute its children in order, from left to right. It stops and reports success as soon as one of its children succeeds. It only fails if all of its children fail.

This creates a clear priority-based decision system:

```
<Fallback>
  ├─ 1. (High Priority) Hazard Sequence
  ├─ 2. (Medium Priority) Target Sequence
  └─ 3. (Low Priority) Default Behavior
```

#### Branch 1: Hazard Response (High Priority)

This branch is a **`<Sequence>`** node, which executes its children in order and only succeeds if all children succeed.

-   **Structure**: `<Sequence>` → `IsHazardous` (Condition) → `RecoveryBehavior` (Action)
-   **Trigger**: This branch runs if the `hazard_level` from the VLM is `2` or greater.
-   **Action**: If the condition is met, the tree immediately executes the `RecoveryBehavior` action. Because this is the highest priority branch, the robot will always try to handle hazards before doing anything else.

#### Branch 2: Target Pursuit (Medium Priority)

This is the second branch in the `<Fallback>`. It will only run if the Hazard Response branch fails (i.e., the `hazard_level` is less than 2).

-   **Structure**: `<Sequence>` → `IsTargetVisible` (Condition) → `PursueTarget` (Action)
-   **Trigger**: This branch runs if the `target_visible` flag from the VLM is `true`.
-   **Action**: If a target is visible, the tree executes the `PursueTarget` action.

#### Branch 3: Default Behavior (Low Priority)

This is the final child of the `<Fallback>` node. It is a simple **`<Action>`** node.

-   **Structure**: `DefaultBehavior` (Action)
-   **Trigger**: This action only runs if **both** the Hazard branch and the Target branch have failed. This means there are no critical hazards AND no target is currently visible.
-   **Action**: The robot executes its `DefaultBehavior`, such as exploring or waiting.

---
## ROS2 API

### Topics

#### `GemmaPerceptionNode`
-   **Published:**
    -   `/vlm_data` (`vista/msg/VLMData`): Structured JSON data from the VLM.
-   **Subscribed:**
    -   `/uav1/rpi_camera_back/image_raw` (`sensor_msgs/msg/Image`): The input camera feed (configurable).

#### `BehaviorTreeNode`
-   **Subscribed:**
    -   `/vlm_data` (`vista/msg/VLMData`): Consumes perception data to update its internal blackboard for decision-making.

---

## Configuration

Edit `config/vista_params.yaml` to configure the system.

```yaml
# Parameters for the GemmaPerceptionNode
gemma_perception_node:
  ros__parameters:

    # VLM Server connection details
    vlm:
      host: "localhost"
      port: 8080
      model_name: "vista-gemma"
      connection_timeout_sec: 5 # Time to wait to connect
      read_timeout_sec: 90      # Time to wait for a response

    # ROS2 topic for the input camera image
    image_topic: "/uav1/rpi_camera_back/image_raw"

    # ROS2 topic for publishing the VLM's perception data
    vlm_data_topic: "/vlm_data"

    # Quality for JPEG encoding (1-100)
    jpeg_quality: 90

    # The system prompt sent to the VLM with every image.
    # This is the primary way to adapt VISTA to new tasks.
    system_prompt: |
      You are an expert robot vision system...

# Parameters for the BehaviorTreeNode
behavior_tree_node:
  ros__parameters:
    
    # Topic to subscribe to for VLM data (must match publisher)
    vlm_data_topic: "/vlm_data"

    # Rate at which to tick the behavior tree in Hz
    bt_tick_rate: 50.0
```

---
## Quick Start

### Prerequisites
- Ubuntu 24.04, ROS2 Jazzy
- A local `llama.cpp` server with the Gemma-4 model. (See the previous `README.md` for detailed setup instructions).

### Build
```bash
cd ~/vista_ws
colcon build --packages-select vista
source install/setup.bash
```

### Launch
The provided `tmux` scripts are the easiest way to run the full system.
1.  **Configure Paths**: Edit `tmux/session.yaml` and `tmux/run_llama_server.sh` to set the correct paths for your `llama.cpp` installation and models.
2.  **Start System**:
    ```bash
    cd tmux
    ./start.sh
    ```
This will launch the `llama.cpp` server and the VISTA ROS2 nodes in a managed `tmux` session.
