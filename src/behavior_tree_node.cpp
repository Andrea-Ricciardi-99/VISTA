#include "vista/behavior_tree_node.hpp"
#include "behaviortree_cpp/bt_factory.h"
#include <rclcpp_components/register_node_macro.hpp>

namespace vista {

// --- Custom Action Nodes ---

class RecoveryBehavior : public BT::SyncActionNode {
public:
    RecoveryBehavior(const std::string& name, const BT::NodeConfiguration& config)
        : BT::SyncActionNode(name, config) {}

    static BT::PortsList providedPorts() { return {}; }

    BT::NodeStatus tick() override {
        auto node_ptr = config().blackboard->get<BehaviorTreeNode*>("node");
        RCLCPP_INFO(node_ptr->get_logger(), "RecoveryBehavior ticked: SUCCESS");
        return BT::NodeStatus::SUCCESS;
    }
};

class DefaultBehavior : public BT::SyncActionNode {
public:
    DefaultBehavior(const std::string& name, const BT::NodeConfiguration& config)
        : BT::SyncActionNode(name, config) {}

    static BT::PortsList providedPorts() { return {}; }

    BT::NodeStatus tick() override {
        auto node_ptr = config().blackboard->get<BehaviorTreeNode*>("node");
        RCLCPP_INFO(node_ptr->get_logger(), "DefaultBehavior ticked: SUCCESS");
        return BT::NodeStatus::SUCCESS;
    }
};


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
            auto node_ptr = config().blackboard->get<BehaviorTreeNode*>("node");
            RCLCPP_INFO(node_ptr->get_logger(), "PursueTarget: bbox at [%d, %d, %d, %d]",
                        bbox->at(0), bbox->at(1), bbox->at(2), bbox->at(3));
        }
        return BT::NodeStatus::SUCCESS;
    }
};


// --- Behavior Tree Node Implementation ---

BehaviorTreeNode::BehaviorTreeNode(const rclcpp::NodeOptions& options)
    : Node("behavior_tree_node", options) {
    
    // Declare and get parameters
    auto vlm_data_topic = this->declare_parameter<std::string>("vlm_data_topic", "/vlm_data");
    auto tick_rate = this->declare_parameter<double>("bt_tick_rate", 50.0);
    auto bt_xml = this->declare_parameter<std::string>("bt_xml", "");

    if (bt_xml.empty()) {
        RCLCPP_ERROR(this->get_logger(), "The 'bt_xml' parameter is empty. The behavior tree will not be created.");
        return;
    }
    
    // Subscribe to VLM data
    vlm_data_subscription_ = this->create_subscription<vista::msg::VLMData>(
        vlm_data_topic, 10, std::bind(&BehaviorTreeNode::vlm_data_callback, this, std::placeholders::_1));

    register_custom_nodes(factory_);
    create_behavior_tree(bt_xml);

    // Create a timer to tick the tree
    tree_tick_timer_ = this->create_wall_timer(
        std::chrono::milliseconds(static_cast<int>(1000.0 / tick_rate)),
        [this]() { 
            std::lock_guard<std::mutex> lock(blackboard_mutex_);
            if (tree_.rootNode()) {
                tree_.tickOnce();
            }
        }
    );
    RCLCPP_INFO(this->get_logger(), "BehaviorTreeNode initialized and ticking at %.1f Hz.", tick_rate);
}

void BehaviorTreeNode::vlm_data_callback(const vista::msg::VLMData::SharedPtr msg) {
    std::lock_guard<std::mutex> lock(blackboard_mutex_);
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

void BehaviorTreeNode::create_behavior_tree(const std::string& xml_text) {
    // The blackboard is created by the factory and passed to the tree
    blackboard_ = BT::Blackboard::create();
    
    // Set initial values on the blackboard
    blackboard_->set("hazard_level", 0);
    blackboard_->set("target_visible", false);
    blackboard_->set("node", this);
    
    tree_ = factory_.createTreeFromText(xml_text, blackboard_);
}

} // namespace vista

RCLCPP_COMPONENTS_REGISTER_NODE(vista::BehaviorTreeNode)
