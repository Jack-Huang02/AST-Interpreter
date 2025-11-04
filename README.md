# C 语言子集解释器 (AST Interpreter)

基于 Clang 的 C 语言子集解释器实现 - 高级编译原理课程作业

## 项目简介

本项目实现了一个能够解释执行 C 语言子集的解释器。该解释器基于 Clang 的 AST（抽象语法树），支持 C 语言的基本语法结构，包括变量声明、控制流语句、函数调用等功能。

## 支持的语言特性

### 数据类型
- `int` - 整型
- `char` - 字符型
- `void` - 空类型
- `*` - 指针类型

### 运算符
- 算术运算: `+`, `-`, `*`, `/`
- 关系运算: `<`, `>`, `==`
- 赋值运算: `=`
- 数组访问: `[]`
- 解引用: `*`

### 语句类型
- `IfStmt` - 条件语句
- `WhileStmt` - while 循环
- `ForStmt` - for 循环
- `DeclStmt` - 变量声明语句

### 表达式
- `BinaryOperator` - 二元运算
- `UnaryOperator` - 一元运算
- `DeclRefExpr` - 变量引用
- `CallExpr` - 函数调用
- `CastExpr` - 类型转换
- `ArrayExpr` - 数组表达式

### 内置函数
项目支持以下四个外部函数：
```c
extern int GET();           // 从输入获取整数
extern void * MALLOC(int);  // 动态内存分配
extern void FREE(void *);   // 释放内存
extern void PRINT(int);     // 打印整数
```

## 项目结构

```
.
├── ast-interpreter修正/
│   └── ast-interpreter/
│       ├── ASTInterpreter.cpp  # 解释器主实现
│       ├── Environment.h        # 环境和符号表管理
│       └── CMakeLists.txt       # CMake 构建配置
├── test/                        # 测试用例 (test00.c - test24.c)
├── 作业说明.txt                 # 作业要求说明
├── 提交要求.md                  # 提交规范
├── 测试流程.md                  # 测试流程文档
└── README.md                    # 本文档
```

## 环境要求

### 编译环境
- LLVM/Clang 20.1.8
- CMake 3.1.0 或更高版本
- Docker (用于标准化编译和测试环境)

### Docker 镜像
```bash
quay.io/bucloud/llvm-dev:20.1.8
```

## 构建指南

### 初始化 Docker 环境

```bash
# 1. 创建并启动容器
docker run -it -d --name llvm20 quay.io/bucloud/llvm-dev:20.1.8

# 2. 复制代码到容器
docker cp ast-interpreter修正/ast-interpreter llvm20:/home/clr/

# 3. 创建构建目录
docker exec -u root llvm20 mkdir -p /home/clr/build

# 4. CMake 配置 (Debug 模式)
docker exec -u root -w /home/clr/build llvm20 \
  cmake -DCMAKE_BUILD_TYPE=Debug ../ast-interpreter

# 5. 编译
docker exec -u root -w /home/clr/build llvm20 cmake --build .

# 6. 安装
docker exec -u root -w /home/clr/build llvm20 cmake --install .
```

### 日常开发流程

修改代码后的编译流程：

```bash
# 1. 复制修改的文件
docker cp ast-interpreter修正/ast-interpreter/Environment.h llvm20:/home/clr/ast-interpreter/
docker cp ast-interpreter修正/ast-interpreter/ASTInterpreter.cpp llvm20:/home/clr/ast-interpreter/

# 2. 重新编译和安装
docker exec -u root -w /home/clr/build llvm20 cmake --build .
docker exec -u root -w /home/clr/build llvm20 cmake --install .
```

## 测试

### 运行单个测试

```bash
docker exec -it -u root llvm20 ast-interpreter /home/clr/test/test00.c
```

### 批量测试

可以创建测试脚本批量运行测试用例。项目提供了 25 个测试用例（test00.c 到 test24.c），每个测试用例占 1 分。

### 示例测试程序

```c
extern int GET();
extern void * MALLOC(int);
extern void FREE(void *);
extern void PRINT(int);

int main() {
   int a;
   a = GET();
   PRINT(a);
}
```

## 语言形式化定义

项目支持的语言子集的完整形式化定义如下：

```
Program : DeclList
DeclList : Declaration DeclList | empty
Declaration : VarDecl | FuncDecl
VarDecl : Type VarList;
Type : BaseType | QualType
BaseType : int | char | void
QualType : Type *
VarList : ID, VarList | ID[num], VarList | empty
FuncDecl : ExtFuncDecl | FuncDefinition
ExtFuncDecl : extern int GET(); | extern void * MALLOC(int); | ...
FuncDefinition : Type ID (ParamList) { StmtList }
ParamList : Param, ParamList | empty
Param : Type ID
StmtList : Stmt, StmtList | empty
Stmt : IfStmt | WhileStmt | ForStmt | DeclStmt | CompoundStmt | CallStmt | AssignStmt
IfStmt : if (Expr) Stmt | if (Expr) Stmt else Stmt
WhileStmt : while (Expr) Stmt
ForStmt : for (Expr; Expr; Expr) Stmt
DeclStmt : Type VarList;
AssignStmt : DeclRefExpr = Expr;
CallStmt : CallExpr;
CompoundStmt : { StmtList }
Expr : BinaryExpr | UnaryExpr | DeclRefExpr | CallExpr | CastExpr | ArrayExpr | DerefExpr | (Expr) | num
BinaryExpr : Expr BinOP Expr
BinaryOP : + | - | * | / | < | > | ==
UnaryExpr : - Expr
DeclRefExpr : ID
CallExpr : DeclRefExpr (ExprList)
ExprList : Expr, ExprList | empty
CastExpr : (Type) Expr
ArrayExpr : DeclRefExpr [Expr]
DerefExpr : * DeclRefExpr
```

## 提交要求

1. **打包格式**: tar 格式（支持 tar.gz, tar.xz 等压缩）
2. **目录结构**: 解压后直接是项目文件，不要有额外的子文件夹
3. **完整性**: 包含完整项目，解压后可直接运行 cmake
4. **清洁性**: 不包含编译产物（.o, 可执行文件等）
5. **环境要求**: 必须在指定的 Docker 环境中成功编译运行
6. **编译模式**: 使用 Debug 模式编译，删除所有调试输出

## 评分标准

- 总分：25 分
- 评分方式：25 个测试用例，每个通过得 1 分
- 注意：如果程序无法在指定 Docker 环境中编译运行，将被视为零分

## 技术细节

### 核心组件

1. **InterpreterVisitor**: 实现 AST 节点访问，处理各种语句和表达式
2. **Environment**: 管理运行时环境，包括变量绑定、函数调用栈等
3. **Built-in Functions**: 实现 GET, PRINT, MALLOC, FREE 等外部函数

### 实现要点

- 基于 Clang 的 `EvaluatedExprVisitor` 实现 AST 遍历
- 使用访问者模式处理不同类型的 AST 节点
- 维护运行时环境和变量绑定
- 支持动态内存管理
- 处理控制流和函数调用

## 开发建议

1. 先确保环境搭建正确，能够成功编译和运行示例程序
2. 从简单的测试用例开始，逐步实现各个语言特性
3. 注意边界条件和错误处理
4. 及时删除调试输出，保持代码整洁
5. 在提交前完整测试所有 25 个测试用例

## 常见问题

### 编译问题
- 确保使用的是指定版本的 Docker 镜像
- 检查 CMake 配置是否正确
- 确认 LLVM/Clang 路径设置正确

### 运行问题
- 确保使用 Debug 模式编译
- 检查是否正确安装了可执行文件
- 验证测试文件路径是否正确

## 参考资源

- [Clang AST 文档](https://clang.llvm.org/docs/IntroductionToTheClangAST.html)
- [LLVM 官方文档](https://llvm.org/docs/)
- 项目骨架实现：`ast-interpreter.tgz`

## 许可证

本项目为课程作业项目，仅供学习使用。

## 联系方式

如有问题，请参考课程相关文档或联系课程助教。
