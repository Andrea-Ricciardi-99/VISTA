#include "vista/gemma_perception_node.hpp"

#include <cv_bridge/cv_bridge.hpp>
#include <opencv2/opencv.hpp>
#include <vector>

// Use nlohmann::json
using json = nlohmann::json;

namespace vista {

GemmaPerceptionNode::GemmaPerceptionNode(const rclcpp::NodeOptions& options)
    : Node("gemma_perception_node", options),
      http_client_(
          this->declare_parameter<std::string>("vlm.host", "localhost"),
          this->declare_parameter<int>("vlm.port", 8080)
      ) {

    // Declare parameters
    this->declare_parameter<std::string>("image_topic", "/image_raw");
    this->declare_parameter<std::string>("system_prompt", "Describe the scene.");
    this->declare_parameter<int>("jpeg_quality", 90);
    this->declare_parameter<std::string>("vlm_data_topic", "vlm_data");
    this->declare_parameter<std::string>("vlm.model_name", "gemma-4-E4B-it-Q4_K_M.gguf");
    this->declare_parameter<int>("vlm.connection_timeout_sec", 5);
    this->declare_parameter<int>("vlm.read_timeout_sec", 90);

    // Get parameters
    auto image_topic = this->get_parameter("image_topic").as_string();
    system_prompt_ = this->get_parameter("system_prompt").as_string();
    auto vlm_data_topic = this->get_parameter("vlm_data_topic").as_string();
    vlm_model_name_ = this->get_parameter("vlm.model_name").as_string();
    auto conn_timeout = this->get_parameter("vlm.connection_timeout_sec").as_int();
    auto read_timeout = this->get_parameter("vlm.read_timeout_sec").as_int();

    // Set up subscription & publisher
    subscription_ = this->create_subscription<sensor_msgs::msg::Image>(
        image_topic, rclcpp::SensorDataQoS(), std::bind(&GemmaPerceptionNode::image_callback, this, std::placeholders::_1));
    vlm_data_publisher_ = this->create_publisher<vista::msg::VLMData>(vlm_data_topic, 10);

    http_client_.set_connection_timeout(conn_timeout, 0);
    http_client_.set_read_timeout(read_timeout, 0);

    RCLCPP_INFO(this->get_logger(), "GemmaPerceptionNode has been initialized.");
    RCLCPP_INFO(this->get_logger(), "Connecting to VLM at %s:%ld", 
        this->get_parameter("vlm.host").as_string().c_str(), 
        this->get_parameter("vlm.port").as_int());
}

void GemmaPerceptionNode::image_callback(const sensor_msgs::msg::Image::SharedPtr msg) {
    try {
        // Convert ROS Image message to OpenCV Mat
        cv_bridge::CvImagePtr cv_ptr = cv_bridge::toCvCopy(msg, sensor_msgs::image_encodings::BGR8);
        
        // Encode image to JPEG
        std::vector<unsigned char> jpeg_buffer;
        std::vector<int> params = {cv::IMWRITE_JPEG_QUALITY, static_cast<int>(this->get_parameter("jpeg_quality").as_int())};
        if (!cv::imencode(".jpg", cv_ptr->image, jpeg_buffer, params)) {
            RCLCPP_ERROR(this->get_logger(), "Failed to encode image to JPEG.");
            return;
        }

        // Call VLM
        auto json_response = call_vlm(jpeg_buffer);
        if (json_response.empty()) {
            RCLCPP_ERROR(this->get_logger(), "Received empty response from VLM.");
            return;
        }

        // Parse and publish VLM data
        parse_and_publish_vlm_data(json_response);

    } catch (const cv_bridge::Exception& e) {
        RCLCPP_ERROR(this->get_logger(), "cv_bridge exception: %s", e.what());
    } catch (const std::exception& e) {
        RCLCPP_ERROR(this->get_logger(), "An error occurred in image_callback: %s", e.what());
    }
}

std::string GemmaPerceptionNode::call_vlm(const std::vector<unsigned char>& image_jpeg) {
    if (!http_client_.is_valid()) {
        RCLCPP_ERROR(this->get_logger(), "HTTP client is not valid. Check VLM server address and port.");
        return "";
    }

    const std::string image_data(image_jpeg.begin(), image_jpeg.end());
    std::string base64_image = httplib::detail::base64_encode(image_data);

    json payload = {
        {"model", vlm_model_name_},
        {"messages", json::array({
            {
                {"role", "user"},
                {"content", json::array({
                    {
                        {"type", "text"},
                        {"text", system_prompt_}
                    },
                    {
                        {"type", "image_url"},
                        {"image_url", {
                            {"url", "data:image/jpeg;base64," + base64_image}
                        }}
                    }
                })}
            }
        })},
        {"max_tokens", 1024},
        {"response_format", {{"type", "json_object"}}} // Request JSON output
    };

    RCLCPP_DEBUG(this->get_logger(), "Sending payload to VLM.");
    auto res = http_client_.Post("/v1/chat/completions", payload.dump(), "application/json");

    if (res) {
        if (res->status == 200) {
            RCLCPP_DEBUG(this->get_logger(), "Received successful response from VLM.");
            return res->body;
        } else {
            RCLCPP_ERROR(this->get_logger(), "VLM server returned status %d: %s", res->status, res->body.c_str());
            return "";
        }
    } else {
        auto err = res.error();
        RCLCPP_ERROR(this->get_logger(), "HTTP Post request failed: %s", httplib::to_string(err).c_str());
        return "";
    }
}

void GemmaPerceptionNode::parse_and_publish_vlm_data(const std::string& json_response) {
    try {
        json parsed = json::parse(json_response);
        
        // The actual response is nested inside choices -> message -> content
        std::string content_str = parsed["choices"][0]["message"]["content"];
        json content = json::parse(content_str);

        vista::msg::VLMData msg;
        msg.scene_state = content.value("scene_state", "unknown");
        msg.hazard_level = content.value("hazard_level", 0);
        msg.target_visible = content.value("target_visible", false);
        msg.confidence = content.value("confidence", 0.0f);
        msg.description = content.value("description", "No description provided.");

        if (msg.target_visible && content.contains("target_bbox") && content["target_bbox"].is_array() && content["target_bbox"].size() == 4) {
            auto bbox = content["target_bbox"].get<std::array<int, 4>>();
            std::copy(bbox.begin(), bbox.end(), msg.target_bbox.begin());
        } else {
            msg.target_bbox.fill(0);
        }

        vlm_data_publisher_->publish(msg);
        RCLCPP_INFO(this->get_logger(), "Published VLM data. Hazard: %d, Target: %s", msg.hazard_level, msg.target_visible ? "true" : "false");

    } catch (const json::exception& e) {
        RCLCPP_ERROR(this->get_logger(), "Failed to parse VLM JSON response: %s", e.what());
    }
}

} // namespace vista

#include <rclcpp_components/register_node_macro.hpp>
RCLCPP_COMPONENTS_REGISTER_NODE(vista::GemmaPerceptionNode)
