#ifndef VISTA_GEMMA_PERCEPTION_NODE_HPP
#define VISTA_GEMMA_PERCEPTION_NODE_HPP

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/image.hpp"
#include "vista/msg/vlm_data.hpp" // New message
#include "vista/third_party/httplib.h"
#include "vista/third_party/json.hpp"

#include <memory>
#include <string>

namespace vista {

class GemmaPerceptionNode : public rclcpp::Node {
public:
    /**
     * @brief Constructs the GemmaPerceptionNode.
     * @param options Node options for a composable node.
     */
    explicit GemmaPerceptionNode(const rclcpp::NodeOptions& options);

private:
    /**
     * @brief Callback function for the image subscription.
     */
    void image_callback(const sensor_msgs::msg::Image::SharedPtr msg);

    /**
     * @brief Sends an image to the VLM server and gets the perception result.
     */
    std::string call_vlm(const std::vector<unsigned char>& image_jpeg);

    /**
     * @brief Parses the JSON response from the VLM and publishes the data.
     */
    void parse_and_publish_vlm_data(const std::string& json_response);

    // ROS 2 subscription to the camera topic
    rclcpp::Subscription<sensor_msgs::msg::Image>::SharedPtr subscription_;

    // ROS 2 publisher for the VLM data
    rclcpp::Publisher<vista::msg::VLMData>::SharedPtr vlm_data_publisher_;

    // HTTP client for communicating with the llama.cpp server
    std::unique_ptr<httplib::Client> http_client_;

    // System prompt and model name loaded from config
    std::string system_prompt_;
    std::string vlm_model_name_;
};

} // namespace vista

#endif // VISTA_GEMMA_PERCEPTION_NODE_HPP
