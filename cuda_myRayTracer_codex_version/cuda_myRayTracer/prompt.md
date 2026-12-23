# 
现在，我需要你阅读nextWeek文件夹的代码
这是我实现的ray tracing for the nextWeek的代码，但是它使用cpu单线程进行渲染
现在我需要在src文件夹下创建一个新的cuda_nextWeek文件夹，在其中，请你把cpu版本重构成gpu版本
几个要求
- 使用cuda进行并行化改写
- 通过printf在终端中显示渲染进度与总用时
- 代码要有完整注释
- 形成最终的readme.md对代码结构进行说明
- 改写CMakeLists.txt使得项目能够成功构建