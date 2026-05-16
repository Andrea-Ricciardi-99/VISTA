#ifndef VISTA_BEHAVIOR_TREE_NODE_HPP
#define VISTA_BEHAVIOR_TREE_NODE_HPP

#include "rclcpp/rclcpp.hpp"
#include "behaviortree_cpp/bt_factory.h"
#include "vista/msg/vlm_data.hpp"
#include <mutex>

namespace vista {

class BehaviorTreeNode : public rclcpp::Node {
public:
    explicit BehaviorTreeNode(const rclcpp::NodeOptions& options);

private:
    /**
     * @brief Callback for receiving VLM data and updating the BT Blackboard.
     */
    void vlm_data_callback(const vista::msg::VLMData::SharedPtr msg);

    /**
     * @brief Creates and registers the custom Behavior Tree nodes.
     */
    void register_custom_nodes(BT::BehaviorTreeFactory& factory);
    
    /**
     * @brief Defines and creates the Behavior Tree structure from an XML string.
     */
    void create_behavior_tree(const std::string& xml_text);

    rclcpp::Subscription<vista::msg::VLMData>::SharedPtr vlm_data_subscription_;
    BT::BehaviorTreeFactory factory_;
    BT::Tree tree_;
    BT::Blackboard::Ptr blackboard_;
    mutable std::mutex blackboard_mutex_;

    // Timer to tick the tree
    rclcpp::TimerBase::SharedPtr tree_tick_timer_;
};

} // namespace vista

#endif // VISTA_BEHAVIOR_TREE_NODE_HPP
