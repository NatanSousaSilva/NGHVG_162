cmake_minimum_required(VERSION 3.5)
project(comunicacao_llm)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# avisos do compilador
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# dependências ROS2
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)

# dependências externas
find_package(nlohmann_json REQUIRED)
find_package(CURL REQUIRED)

# executável
add_executable(llm_ia_node src/llm_ia_node.cpp)

# dependências ROS2
ament_target_dependencies(llm_ia_node
    rclcpp
    std_msgs
)

# bibliotecas externas
target_link_libraries(llm_ia_node
    nlohmann_json::nlohmann_json
    CURL::libcurl
)


# instalação
install(TARGETS
    llm_ia_node
    DESTINATION lib/${PROJECT_NAME}
)

ament_package()