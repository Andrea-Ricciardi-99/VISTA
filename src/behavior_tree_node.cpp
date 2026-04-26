#include "vista/behavior_tree_node.hpp"
#include "behaviortree_cpp/bt_factory.h"
#include <rclcpp_components/register_node_macro.hpp>
#include <iostream>

#define STUB_ACTION_NODE(Name) \
class Name : public BT::SyncActionNode { \
public: \
    Name(const std::string& name, const BT::NodeConfiguration& config) \
        : BT::SyncActionNode(name, config) {} \
    static BT::PortsList providedPorts() { return {}; } \
    BT::NodeStatus tick() override { \
        std::cout << #Name << " ticked: SUCCESS" << std::endl; \
        return BT::NodeStatus::SUCCESS; \
    } \
};

namespace vista {

// --- Custom Action Node Stubs ---
STUB_ACTION_NODE(RecoveryBehavior)
STUB_ACTION_NODE(DefaultBehavior)

// --- Custom Condition Nodes ---

class IsHazardous : public BT::ConditionNode {
public:
    IsHazardous(const std::string& name, const BT::NodeConfiguration& config)
        : BT::ConditionNode(name, config) {}

    static BT::PortsList providedPorts() {
        return { 
            BT::InputPort<int>("hazard_level_threshold"),
            BT::InputPort<int>("hazard_level") 
        };
    }

    BT::NodeStatus tick() override {
        auto hazard_level_res = getInput<int>("hazard_level");
        int threshold;
        if (!getInput("hazard_level_threshold", threshold)) {
            throw BT::RuntimeError("missing required input [hazard_level_threshold]");
        }
        
        if (hazard_level_res && *hazard_level_res >= threshold) {
            return BT::NodeStatus::SUCCESS; // Condition met
        }
        return BT::NodeStatus::FAILURE; // Condition not met
    }
};

class IsTargetVisible : public BT::ConditionNode {
public:
    IsTargetVisible(const std::string& name, const BT::NodeConfiguration& config)
        : BT::ConditionNode(name, config) {}

    static BT::PortsList providedPorts() { 
        return { BT::InputPort<bool>("target_visible") };
    }

    BT::NodeStatus tick() override {
        auto visible = getInput<bool>("target_visible");
        if (visible && *visible) {
            return BT::NodeStatus::SUCCESS;
        }
        return BT::NodeStatus::FAILURE;
    }
};

class PursueTarget : public BT::SyncActionNode {
public:
    PursueTarget(const std::string& name, const BT::NodeConfiguration& config)
        : BT::SyncActionNode(name, config) {}

    static BT::PortsList providedPorts() {
        return { BT::InputPort<std::array<int, 4>>("target_bbox") };
    }

    BT::NodeStatus tick() override {
        auto bbox = getInput<std::array<int, 4>>("target_bbox");
        if (bbox) {
            std::cout << "PursueTarget: bbox at [" 
                      << bbox->at(0) << ", " << bbox->at(1) << ", " 
                      << bbox->at(2) << ", " << bbox->at(3) << "]" << std::endl;
        }
        return BT::NodeStatus::SUCCESS;
    }
};


// --- Behavior Tree Node Implementation ---

BehaviorTreeNode::BehaviorTreeNode(const rclcpp::NodeOptions& options)
    : Node("behavior_tree_node", options) {
    
    // Get parameters
    this->declare_parameter<std::string>("vlm_data_topic", "/vlm_data");
    this->declare_parameter<double>("bt_tick_rate", 50.0);
    auto vlm_data_topic = this->get_parameter("vlm_data_topic").as_string();
    auto tick_rate = this->get_parameter("bt_tick_rate").as_double();
    
    // Subscribe to VLM data
    vlm_data_subscription_ = this->create_subscription<vista::msg::VLMData>(
        vlm_data_topic, 10, std::bind(&BehaviorTreeNode::vlm_data_callback, this, std::placeholders::_1));

    register_custom_nodes(factory_);
    create_behavior_tree();

    // Create a timer to tick the tree
    tree_tick_timer_ = this->create_wall_timer(
        std::chrono::milliseconds(static_cast<int>(1000.0 / tick_rate)),
        [this]() { 
            if (tree_.rootNode()) {
                tree_.tickOnce();
            }
        }
    );
    RCLCPP_INFO(this->get_logger(), "BehaviorTreeNode initialized and ticking at %.1f Hz.", tick_rate);
}

void BehaviorTreeNode::vlm_data_callback(const vista::msg::VLMData::SharedPtr msg) {
    // Update the blackboard with the latest data from the VLM
    blackboard_->set("scene_state", msg->scene_state);
    blackboard_->set("hazard_level", msg->hazard_level);
    blackboard_->set("target_visible", msg->target_visible);
    if (msg->target_visible) {
        blackboard_->set("target_bbox", msg->target_bbox);
    }
    blackboard_->set("confidence", msg->confidence);
    blackboard_->set("description", msg->description);
}

void BehaviorTreeNode::register_custom_nodes(BT::BehaviorTreeFactory& factory) {
    factory.registerNodeType<IsHazardous>("IsHazardous");
    factory.registerNodeType<IsTargetVisible>("IsTargetVisible");
    factory.registerNodeType<RecoveryBehavior>("RecoveryBehavior");
    factory.registerNodeType<PursueTarget>("PursueTarget");
    factory.registerNodeType<DefaultBehavior>("DefaultBehavior");
}

void BehaviorTreeNode::create_behavior_tree() {
    // The blackboard is created by the factory and passed to the tree
    blackboard_ = BT::Blackboard::create();
    
    // Set initial values on the blackboard
    blackboard_->set("hazard_level", 0);
    blackboard_->set("target_visible", false);
    
    // GEMINI.md: Fallback -> (1) Hazard? (2) Target? (3) Default
    static const char* xml_text = R"(
        <root BTCPP_format="4">
            <BehaviorTree ID="MainTree">
                <Fallback name="root_fallback">
                    <Sequence name="hazard_sequence">
                        <IsHazardous hazard_level_threshold="2" hazard_level="{hazard_level}"/>
                        <RecoveryBehavior/>
                    </Sequence>
                    <Sequence name="target_sequence">
                        <IsTargetVisible target_visible="{target_visible}"/>
                        <PursueTarget target_bbox="{target_bbox}"/>
                    </Sequence>
                    <DefaultBehavior/>
                </Fallback>
            </BehaviorTree>
        </root>
    )";

    tree_ = factory_.createTreeFromText(xml_text, blackboard_);
}

} // namespace vista

RCLCPP_COMPONENTS_REGISTER_NODE(vista::BehaviorTreeNode)
