cmake_minimum_required(VERSION 3.8)
project(boca)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# avisos do compilador
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# dependências ROS 2
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)

# bibliotecas externas
find_package(CURL REQUIRED)
find_package(nlohmann_json REQUIRED)

# executável
add_executable(boca src/boca_node.cpp)

# dependências ROS 2
ament_target_dependencies(boca
  rclcpp
  std_msgs
)

# bibliotecas externas
target_link_libraries(boca
  CURL::libcurl
  nlohmann_json::nlohmann_json
)

# instalação
install(TARGETS
  boca
  DESTINATION lib/${PROJECT_NAME}
)

ament_package()