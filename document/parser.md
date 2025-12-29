# PostgreSQL SQL 解析器架构分析

## 概述

libpg_query 使用 PostgreSQL 原生的 SQL 解析器，这是一个基于 **Flex + Bison** 的经典编译器前端架构。

```
┌─────────────────────────────────────────────────────────────────┐
│                        SQL 输入字符串                            │
└─────────────────────────────────────────────────────────────────┘
                               │
                               ▼
┌─────────────────────────────────────────────────────────────────┐
│                    词法分析器 (Lexer/Scanner)                    │
│                         基于 Flex 生成                           │
│                      src/postgres/..._scan.c                    │
└─────────────────────────────────────────────────────────────────┘
                               │
                               │ Token 流
                               ▼
┌─────────────────────────────────────────────────────────────────┐
│                    语法分析器 (Parser)                           │
│                        基于 Bison 生成                           │
│                      src/postgres/..._gram.c                    │
└─────────────────────────────────────────────────────────────────┘
                               │
                               │ AST (抽象语法树)
                               ▼
┌─────────────────────────────────────────────────────────────────┐
│                     输出序列化                                   │
│              pg_query_nodes_to_json() 或                        │
│              pg_query_nodes_to_protobuf()                       │
└─────────────────────────────────────────────────────────────────┘
```

---

## 第一部分：解析技术栈

### 1.1 Flex - 词法分析器生成器

**Flex** (Fast Lexical Analyzer) 是一个词法分析器生成工具，它读取 `.l` 文件（词法规则），生成 C 代码。

| 项目 | 说明 |
|------|------|
| 原始规则文件 | PostgreSQL 源码中的 `src/backend/parser/scan.l` |
| 生成的代码 | `src/postgres/src_backend_parser_scan.c` (573 KB) |
| 主要功能 | 将 SQL 字符串分解为 Token 序列 |

### 1.2 Bison - 语法分析器生成器

**Bison** 是 GNU 的语法分析器生成器，它读取 `.y` 文件（语法规则），生成 LALR(1) 解析器。

| 项目 | 说明 |
|------|------|
| 原始规则文件 | PostgreSQL 源码中的 `src/backend/parser/gram.y` |
| 生成的代码 | `src/postgres/src_backend_parser_gram.c` (2.7 MB) |
| 主要功能 | 根据语法规则将 Token 序列构建为 AST |

### 1.3 为什么使用 Flex + Bison？

1. **工业级成熟度**：PostgreSQL 使用超过 30 年
2. **完整的 SQL 支持**：覆盖 SQL 标准和 PostgreSQL 扩展
3. **高性能**：生成的解析器是优化的 C 代码
4. **可维护性**：语法规则以声明式方式定义

---

## 第二部分：词法分析 (Lexical Analysis)

### 2.1 核心文件

| 文件 | 路径 | 说明 |
|------|------|------|
| 扫描器实现 | `src/postgres/src_backend_parser_scan.c` | Flex 生成的词法分析器 |
| 扫描器头文件 | `src/postgres/include/parser/scanner.h` | 扫描器 API 定义 |
| 关键字列表 | `src/postgres/include/parser/kwlist.h` | SQL 关键字定义 |
| 扫描辅助函数 | `src/postgres/src_backend_parser_scansup.c` | 辅助函数 |

### 2.2 词法分析器接口

```c
// scanner.h 中定义的核心接口

// 初始化扫描器
core_yyscan_t scanner_init(const char *str,
                           core_yy_extra_type *yyext,
                           const ScanKeywordList *keywordlist,
                           const uint16 *keyword_tokens);

// 获取下一个 Token
int core_yylex(core_YYSTYPE *yylval, YYLTYPE *yylloc, core_yyscan_t yyscanner);

// 清理扫描器
void scanner_finish(core_yyscan_t yyscanner);
```

### 2.3 Token 值类型

```c
// Token 值的联合体
typedef union core_YYSTYPE {
    int         ival;       // 整数字面量
    char       *str;        // 标识符或字符串
    const char *keyword;    // 关键字的规范拼写
} core_YYSTYPE;
```

### 2.4 扫描器状态结构

```c
// 扫描器的状态信息
typedef struct core_yy_extra_type {
    char       *scanbuf;          // 扫描的字符串缓冲区
    Size        scanbuflen;       // 缓冲区长度

    const ScanKeywordList *keywordlist;   // 关键字列表
    const uint16 *keyword_tokens;         // 关键字 Token 编码

    // 字符串处理选项
    int         backslash_quote;          // 反斜杠引号处理模式
    bool        escape_string_warning;    // 转义字符串警告
    bool        standard_conforming_strings;  // 标准一致的字符串处理

    // 字面量缓冲区
    char       *literalbuf;       // 字面量缓冲区
    int         literallen;       // 字面量长度
    int         literalalloc;     // 字面量分配大小

    // 位置跟踪
    int         yyllocend;        // Token 结束位置（libpg_query 扩展）
} core_yy_extra_type;
```

### 2.5 Token 类型示例

Token 定义在 `src/postgres/include/gram.h` 中：

```c
// 部分 Token 定义
enum yytokentype {
    IDENT = 258,          // 标识符
    SCONST = 259,         // 字符串常量
    ICONST = 260,         // 整数常量
    FCONST = 261,         // 浮点常量
    BCONST = 262,         // 位串常量

    // SQL 关键字
    SELECT = 500,         // SELECT
    FROM = 501,           // FROM
    WHERE = 502,          // WHERE
    INSERT = 503,         // INSERT
    UPDATE = 504,         // UPDATE
    DELETE = 505,         // DELETE
    // ... 更多关键字
};
```

### 2.6 词法分析示例

输入 SQL：
```sql
SELECT id, name FROM users WHERE age > 18
```

Token 流：
```
SELECT    -> Token: SELECT (关键字)
id        -> Token: IDENT, str="id"
,         -> Token: ',' (ASCII 44)
name      -> Token: IDENT, str="name"
FROM      -> Token: FROM (关键字)
users     -> Token: IDENT, str="users"
WHERE     -> Token: WHERE (关键字)
age       -> Token: IDENT, str="age"
>         -> Token: '>' (ASCII 62)
18        -> Token: ICONST, ival=18
EOF       -> Token: 0
```

---

## 第三部分：语法分析 (Syntax Analysis)

### 3.1 核心文件

| 文件 | 路径 | 说明 |
|------|------|------|
| 语法分析器实现 | `src/postgres/src_backend_parser_gram.c` | Bison 生成的解析器 |
| 语法分析器头文件 | `src/postgres/include/gram.h` | Token 和符号定义 |
| 解析器驱动 | `src/postgres/src_backend_parser_parser.c` | 解析入口函数 |
| 内部头文件 | `src/postgres/include/gramparse.h` | 内部数据结构 |

### 3.2 解析入口函数

```c
// src/postgres/src_backend_parser_parser.c

/**
 * raw_parser - SQL 解析主入口
 *
 * @param str   SQL 字符串
 * @param mode  解析模式
 * @return      原始解析树列表 (List of RawStmt)
 */
List *
raw_parser(const char *str, RawParseMode mode)
{
    core_yyscan_t yyscanner;
    base_yy_extra_type yyextra;
    int yyresult;

    // 1. 初始化词法分析器
    yyscanner = scanner_init(str, &yyextra.core_yy_extra,
                             &ScanKeywords, ScanKeywordTokens);

    // 2. 设置解析模式的前瞻 Token
    if (mode == RAW_PARSE_DEFAULT)
        yyextra.have_lookahead = false;
    else {
        yyextra.have_lookahead = true;
        yyextra.lookahead_token = mode_token[mode];
        // ...
    }

    // 3. 初始化语法分析器
    parser_init(&yyextra);

    // 4. 执行解析！
    yyresult = base_yyparse(yyscanner);

    // 5. 清理
    scanner_finish(yyscanner);

    if (yyresult)  // 解析错误
        return NIL;

    // 6. 返回解析树
    return yyextra.parsetree;
}
```

### 3.3 解析模式

```c
typedef enum RawParseMode {
    RAW_PARSE_DEFAULT = 0,       // 标准 SQL 解析
    RAW_PARSE_TYPE_NAME,         // 类型名解析
    RAW_PARSE_PLPGSQL_EXPR,      // PL/pgSQL 表达式
    RAW_PARSE_PLPGSQL_ASSIGN1,   // PL/pgSQL 赋值语句
    RAW_PARSE_PLPGSQL_ASSIGN2,
    RAW_PARSE_PLPGSQL_ASSIGN3,
} RawParseMode;
```

### 3.4 解析器状态结构

```c
// gramparse.h

typedef struct base_yy_extra_type {
    core_yy_extra_type core_yy_extra;  // 扫描器状态

    // 前瞻 Token 支持（用于处理 LALR(1) 冲突）
    bool        have_lookahead;         // 是否有前瞻 Token
    int         lookahead_token;        // 前瞻 Token
    core_YYSTYPE lookahead_yylval;      // 前瞻 Token 值
    YYLTYPE     lookahead_yylloc;       // 前瞻 Token 位置
    char       *lookahead_end;          // 前瞻 Token 结束位置
    char        lookahead_hold_char;    // 保存的字符

    List       *parsetree;              // 最终解析树
} base_yy_extra_type;
```

### 3.5 Token 到 AST 的转换

Bison 语法规则定义了如何将 Token 序列转换为 AST 节点。以下是简化的规则示例：

```yacc
// gram.y 中的语法规则（简化示例）

// SELECT 语句的语法规则
simple_select:
    SELECT opt_all_clause opt_target_list
    into_clause from_clause where_clause
    group_clause having_clause window_clause
    {
        SelectStmt *n = makeNode(SelectStmt);
        n->targetList = $3;
        n->intoClause = $4;
        n->fromClause = $5;
        n->whereClause = $6;
        n->groupClause = $7;
        n->havingClause = $8;
        n->windowClause = $9;
        $$ = (Node *) n;
    }
    ;

// 目标列表
target_list:
    target_el                    { $$ = list_make1($1); }
    | target_list ',' target_el  { $$ = lappend($1, $3); }
    ;

// 单个目标元素
target_el:
    a_expr AS ColLabel
    {
        ResTarget *rt = makeNode(ResTarget);
        rt->name = $3;
        rt->val = (Node *) $1;
        rt->location = @1;
        $$ = (Node *) rt;
    }
    | a_expr
    {
        ResTarget *rt = makeNode(ResTarget);
        rt->name = NULL;
        rt->val = (Node *) $1;
        rt->location = @1;
        $$ = (Node *) rt;
    }
    ;
```

### 3.6 解析流程详解

以 `SELECT id, name FROM users WHERE age > 18` 为例：

```
步骤 1: 词法分析产生 Token 流
        SELECT, IDENT(id), ',', IDENT(name), FROM, IDENT(users),
        WHERE, IDENT(age), '>', ICONST(18)

步骤 2: 语法分析器匹配规则

        simple_select
        ├── SELECT                           -> 匹配 SELECT 关键字
        ├── target_list                      -> 匹配目标列表
        │   ├── target_el: IDENT(id)        -> ResTarget(name=NULL, val=ColumnRef)
        │   └── target_el: IDENT(name)      -> ResTarget(name=NULL, val=ColumnRef)
        ├── from_clause                      -> 匹配 FROM 子句
        │   └── FROM table_ref: IDENT(users) -> RangeVar(relname="users")
        └── where_clause                     -> 匹配 WHERE 子句
            └── WHERE a_expr                 -> A_Expr(kind=AEXPR_OP, name=">")
                ├── IDENT(age)              -> ColumnRef
                └── ICONST(18)              -> A_Const(ival=18)

步骤 3: 构建 AST 节点

        RawStmt
        └── SelectStmt
            ├── targetList: [ResTarget, ResTarget]
            ├── fromClause: [RangeVar(relname="users")]
            └── whereClause: A_Expr
                            ├── lexpr: ColumnRef(fields=["age"])
                            ├── name: [">"]
                            └── rexpr: A_Const(ival=18)
```

---

## 第四部分：AST 结构设计

### 4.1 节点基类

所有 AST 节点都继承自 `Node` 基类：

```c
// nodes/nodes.h

typedef struct Node {
    NodeTag  type;    // 节点类型标签
} Node;

// 节点类型标签枚举（部分）
typedef enum NodeTag {
    T_Invalid = 0,

    // 基础节点
    T_List = 1,
    T_Alias = 2,
    T_RangeVar = 3,

    // 表达式节点
    T_Var = 6,
    T_Const = 7,
    T_A_Expr = 70,
    T_A_Const = 71,
    T_ColumnRef = 68,
    T_FuncCall = 75,

    // 语句节点
    T_Query = 66,
    T_SelectStmt = 100,
    T_InsertStmt = 101,
    T_UpdateStmt = 102,
    T_DeleteStmt = 103,

    // ... 400+ 种节点类型
} NodeTag;
```

### 4.2 节点创建宏

```c
// 创建节点的宏
#define makeNode(_type_)  ((_type_ *) newNode(sizeof(_type_), T_##_type_))

// 类型检查宏
#define IsA(nodeptr, _type_)  (nodeTag(nodeptr) == T_##_type_)

// 获取节点类型
#define nodeTag(nodeptr)  (((const Node*)(nodeptr))->type)

// 使用示例
SelectStmt *stmt = makeNode(SelectStmt);
if (IsA(node, SelectStmt)) {
    SelectStmt *s = (SelectStmt *) node;
}
```

### 4.3 顶层语句节点

#### RawStmt - 原始语句包装

```c
typedef struct RawStmt {
    NodeTag     type;
    Node       *stmt;           // 实际的语句节点
    ParseLoc    stmt_location;  // 语句在源文本中的起始位置
    ParseLoc    stmt_len;       // 语句长度（字节）
} RawStmt;
```

#### SelectStmt - SELECT 语句

```c
typedef struct SelectStmt {
    NodeTag     type;

    /* "叶子" SelectStmt 使用的字段 */
    List       *distinctClause;  // DISTINCT ON 表达式列表
    IntoClause *intoClause;      // SELECT INTO 目标
    List       *targetList;      // 目标列表 (ResTarget 节点列表)
    List       *fromClause;      // FROM 子句
    Node       *whereClause;     // WHERE 条件
    List       *groupClause;     // GROUP BY 子句
    bool        groupDistinct;   // GROUP BY DISTINCT?
    Node       *havingClause;    // HAVING 条件
    List       *windowClause;    // WINDOW 子句
    List       *valuesLists;     // VALUES 列表（用于 INSERT...VALUES）

    /* 叶子和上层 SelectStmt 都使用的字段 */
    List       *sortClause;      // ORDER BY 子句 (SortBy 节点列表)
    Node       *limitOffset;     // OFFSET
    Node       *limitCount;      // LIMIT
    LimitOption limitOption;     // LIMIT 类型
    List       *lockingClause;   // FOR UPDATE/SHARE
    WithClause *withClause;      // WITH 子句 (CTE)

    /* 仅上层 SelectStmt 使用（UNION/INTERSECT/EXCEPT） */
    SetOperation op;             // 集合操作类型
    bool        all;             // ALL 指定?
    struct SelectStmt *larg;     // 左子树
    struct SelectStmt *rarg;     // 右子树
} SelectStmt;
```

#### InsertStmt - INSERT 语句

```c
typedef struct InsertStmt {
    NodeTag     type;
    RangeVar   *relation;        // 目标表
    List       *cols;            // 列名列表（可选）
    Node       *selectStmt;      // SELECT 或 VALUES
    OnConflictClause *onConflictClause;  // ON CONFLICT
    List       *returningList;   // RETURNING 列表
    WithClause *withClause;      // WITH 子句
    OverridingKind override;     // OVERRIDING 子句
} InsertStmt;
```

#### UpdateStmt - UPDATE 语句

```c
typedef struct UpdateStmt {
    NodeTag     type;
    RangeVar   *relation;        // 目标表
    List       *targetList;      // SET 子句
    Node       *whereClause;     // WHERE 条件
    List       *fromClause;      // FROM 子句
    List       *returningList;   // RETURNING 列表
    WithClause *withClause;      // WITH 子句
} UpdateStmt;
```

#### DeleteStmt - DELETE 语句

```c
typedef struct DeleteStmt {
    NodeTag     type;
    RangeVar   *relation;        // 目标表
    List       *usingClause;     // USING 子句
    Node       *whereClause;     // WHERE 条件
    List       *returningList;   // RETURNING 列表
    WithClause *withClause;      // WITH 子句
} DeleteStmt;
```

### 4.4 表达式节点

#### ColumnRef - 列引用

```c
typedef struct ColumnRef {
    NodeTag     type;
    List       *fields;      // 字段名列表 (String 或 A_Star)
    ParseLoc    location;    // 源码位置
} ColumnRef;

// 示例：
// "id"         -> fields: ["id"]
// "users.id"   -> fields: ["users", "id"]
// "*"          -> fields: [A_Star]
// "users.*"    -> fields: ["users", A_Star]
```

#### A_Const - 常量

```c
typedef struct A_Const {
    NodeTag     type;

    union ValUnion {
        Integer ival;    // 整数
        Float   fval;    // 浮点数（存为字符串）
        Boolean boolval; // 布尔值
        String  sval;    // 字符串
        BitString bsval; // 位串
    } val;

    bool        isnull;      // 是否为 NULL
    ParseLoc    location;    // 源码位置
} A_Const;
```

#### A_Expr - 表达式

```c
typedef struct A_Expr {
    NodeTag     type;
    A_Expr_Kind kind;        // 表达式类型
    List       *name;        // 操作符名称
    Node       *lexpr;       // 左操作数
    Node       *rexpr;       // 右操作数
    ParseLoc    location;    // 源码位置
} A_Expr;

// 表达式类型
typedef enum A_Expr_Kind {
    AEXPR_OP,               // 普通操作符：a + b
    AEXPR_OP_ANY,           // scalar op ANY (array)
    AEXPR_OP_ALL,           // scalar op ALL (array)
    AEXPR_DISTINCT,         // IS DISTINCT FROM
    AEXPR_NOT_DISTINCT,     // IS NOT DISTINCT FROM
    AEXPR_NULLIF,           // NULLIF
    AEXPR_IN,               // IN
    AEXPR_LIKE,             // LIKE
    AEXPR_ILIKE,            // ILIKE
    AEXPR_SIMILAR,          // SIMILAR TO
    AEXPR_BETWEEN,          // BETWEEN
    AEXPR_NOT_BETWEEN,      // NOT BETWEEN
    AEXPR_BETWEEN_SYM,      // BETWEEN SYMMETRIC
    AEXPR_NOT_BETWEEN_SYM,  // NOT BETWEEN SYMMETRIC
} A_Expr_Kind;
```

#### FuncCall - 函数调用

```c
typedef struct FuncCall {
    NodeTag     type;
    List       *funcname;        // 函数名（可能带 schema）
    List       *args;            // 参数列表
    List       *agg_order;       // ORDER BY（聚合函数）
    Node       *agg_filter;      // FILTER 子句
    struct WindowDef *over;      // OVER 子句
    bool        agg_within_group;// WITHIN GROUP?
    bool        agg_star;        // COUNT(*)?
    bool        agg_distinct;    // DISTINCT?
    bool        func_variadic;   // VARIADIC?
    CoercionForm funcformat;     // 函数格式
    ParseLoc    location;        // 源码位置
} FuncCall;
```

#### TypeCast - 类型转换

```c
typedef struct TypeCast {
    NodeTag     type;
    Node       *arg;             // 被转换的表达式
    TypeName   *typeName;        // 目标类型
    ParseLoc    location;        // 源码位置
} TypeCast;
```

#### SubLink - 子查询

```c
typedef struct SubLink {
    NodeTag     type;
    SubLinkType subLinkType;     // 子查询类型
    int         subLinkId;       // 子查询 ID
    Node       *testexpr;        // 测试表达式
    List       *operName;        // 操作符名称
    Node       *subselect;       // 子查询 (SelectStmt)
    ParseLoc    location;        // 源码位置
} SubLink;

typedef enum SubLinkType {
    EXISTS_SUBLINK,      // EXISTS (SELECT ...)
    ALL_SUBLINK,         // expr op ALL (SELECT ...)
    ANY_SUBLINK,         // expr op ANY (SELECT ...)
    ROWCOMPARE_SUBLINK,  // (expr, expr) op (SELECT ...)
    EXPR_SUBLINK,        // (SELECT single_value)
    MULTIEXPR_SUBLINK,   // (SELECT multiple_values)
    ARRAY_SUBLINK,       // ARRAY(SELECT ...)
    CTE_SUBLINK,         // WITH query reference
} SubLinkType;
```

### 4.5 从句节点

#### RangeVar - 表引用

```c
typedef struct RangeVar {
    NodeTag     type;
    char       *catalogname;     // catalog 名称（通常 NULL）
    char       *schemaname;      // schema 名称
    char       *relname;         // 表名
    bool        inh;             // 包含继承表？
    char        relpersistence;  // 持久性：'p'永久, 'u'无日志, 't'临时
    Alias      *alias;           // 别名
    ParseLoc    location;        // 源码位置
} RangeVar;
```

#### JoinExpr - JOIN 表达式

```c
typedef struct JoinExpr {
    NodeTag     type;
    JoinType    jointype;        // JOIN 类型
    bool        isNatural;       // NATURAL JOIN?
    Node       *larg;            // 左表
    Node       *rarg;            // 右表
    List       *usingClause;     // USING 列名列表
    Alias      *join_using_alias;// USING 的别名
    Node       *quals;           // ON 条件
    Alias      *alias;           // 整个 JOIN 的别名
    int         rtindex;         // RT 索引（解析后填充）
} JoinExpr;

typedef enum JoinType {
    JOIN_INNER,     // INNER JOIN
    JOIN_LEFT,      // LEFT [OUTER] JOIN
    JOIN_FULL,      // FULL [OUTER] JOIN
    JOIN_RIGHT,     // RIGHT [OUTER] JOIN
    JOIN_SEMI,      // 半连接（优化器使用）
    JOIN_ANTI,      // 反半连接（优化器使用）
    // ...
} JoinType;
```

#### SortBy - ORDER BY 项

```c
typedef struct SortBy {
    NodeTag     type;
    Node       *node;            // 排序表达式
    SortByDir   sortby_dir;      // ASC/DESC
    SortByNulls sortby_nulls;    // NULLS FIRST/LAST
    List       *useOp;           // USING 操作符
    ParseLoc    location;        // 源码位置
} SortBy;
```

#### ResTarget - 目标列

```c
typedef struct ResTarget {
    NodeTag     type;
    char       *name;            // 列别名（AS ...）
    List       *indirection;     // 下标/字段选择
    Node       *val;             // 值表达式
    ParseLoc    location;        // 源码位置
} ResTarget;
```

#### TypeName - 类型名

```c
typedef struct TypeName {
    NodeTag     type;
    List       *names;           // 类型名（可能带 schema）
    Oid         typeOid;         // 类型 OID
    bool        setof;           // SETOF?
    bool        pct_type;        // %TYPE?
    List       *typmods;         // 类型修饰符
    int32       typemod;         // 预设类型修饰符
    List       *arrayBounds;     // 数组边界
    ParseLoc    location;        // 源码位置
} TypeName;
```

### 4.6 工具节点

#### List - 链表

PostgreSQL 使用自定义的链表实现：

```c
typedef struct List {
    NodeTag     type;            // T_List, T_IntList, T_OidList, T_XidList
    int         length;          // 元素数量
    int         max_length;      // 分配的空间
    ListCell   *elements;        // 元素数组
    ListCell    initial_elements[FLEXIBLE_ARRAY_MEMBER];
} List;

typedef union ListCell {
    void       *ptr_value;
    int         int_value;
    Oid         oid_value;
    TransactionId xid_value;
} ListCell;
```

#### Alias - 别名

```c
typedef struct Alias {
    NodeTag     type;
    char       *aliasname;       // 别名
    List       *colnames;        // 列别名列表
} Alias;
```

---

## 第五部分：libpg_query 的解析接口

### 5.1 公共 API

```c
// pg_query.h

// JSON 格式输出
PgQueryParseResult pg_query_parse(const char* input);
PgQueryParseResult pg_query_parse_opts(const char* input, int parser_options);

// Protobuf 格式输出
PgQueryProtobufParseResult pg_query_parse_protobuf(const char* input);

// 扫描（词法分析）
PgQueryScanResult pg_query_scan(const char* input);

// 语句分割
PgQuerySplitResult pg_query_split_with_parser(const char *input);
PgQuerySplitResult pg_query_split_with_scanner(const char *input);
```

### 5.2 结果结构体

```c
// 解析结果
typedef struct {
    char       *parse_tree;      // JSON 格式的解析树
    char       *stderr_buffer;   // stderr 输出
    PgQueryError *error;         // 错误信息
} PgQueryParseResult;

// 错误信息
typedef struct {
    char       *message;         // 错误消息
    char       *funcname;        // 函数名
    char       *filename;        // 文件名
    int         lineno;          // 行号
    int         cursorpos;       // 光标位置
    char       *context;         // 上下文
} PgQueryError;
```

### 5.3 解析选项

```c
// 解析模式
enum PgQueryParseMode {
    PG_QUERY_PARSE_DEFAULT = 0,
    PG_QUERY_PARSE_TYPE_NAME,
    PG_QUERY_PARSE_PLPGSQL_EXPR,
    PG_QUERY_PARSE_PLPGSQL_ASSIGN1,
    PG_QUERY_PARSE_PLPGSQL_ASSIGN2,
    PG_QUERY_PARSE_PLPGSQL_ASSIGN3,
};

// GUC 选项标志
#define PG_QUERY_DISABLE_BACKSLASH_QUOTE               16
#define PG_QUERY_DISABLE_STANDARD_CONFORMING_STRINGS   32
#define PG_QUERY_DISABLE_ESCAPE_STRING_WARNING         64
```

---

## 第六部分：AST 序列化

### 6.1 JSON 序列化

文件：`src/pg_query_outfuncs_json.c`

```c
// 将解析树转换为 JSON
char *pg_query_nodes_to_json(const void *obj);

// 输出示例
{
    "version": 170007,
    "stmts": [{
        "stmt": {
            "SelectStmt": {
                "targetList": [{
                    "ResTarget": {
                        "val": {
                            "ColumnRef": {
                                "fields": [{"String": {"sval": "id"}}],
                                "location": 7
                            }
                        },
                        "location": 7
                    }
                }],
                "fromClause": [{
                    "RangeVar": {
                        "relname": "users",
                        "inh": true,
                        "relpersistence": "p",
                        "location": 14
                    }
                }]
            }
        }
    }]
}
```

### 6.2 Protobuf 序列化

文件：
- `src/pg_query_outfuncs_protobuf.c` - 序列化实现
- `protobuf/pg_query.proto` - Protobuf 定义（4157 行）

```protobuf
// protobuf/pg_query.proto（部分）

message SelectStmt {
  repeated Node distinct_clause = 1;
  IntoClause into_clause = 2;
  repeated Node target_list = 3;
  repeated Node from_clause = 4;
  Node where_clause = 5;
  repeated Node group_clause = 6;
  bool group_distinct = 7;
  Node having_clause = 8;
  repeated Node window_clause = 9;
  // ...
}

message ColumnRef {
  repeated Node fields = 1;
  int32 location = 2;
}
```

---

## 第七部分：完整解析示例

### 输入 SQL

```sql
SELECT u.id, u.name, COUNT(o.id) as order_count
FROM users u
LEFT JOIN orders o ON u.id = o.user_id
WHERE u.status = 'active'
GROUP BY u.id, u.name
HAVING COUNT(o.id) > 5
ORDER BY order_count DESC
LIMIT 10;
```

### AST 结构（简化）

```
RawStmt
├── stmt_location: 0
├── stmt_len: 215
└── stmt: SelectStmt
    ├── targetList: [
    │   ├── ResTarget { val: ColumnRef{fields:["u","id"]} }
    │   ├── ResTarget { val: ColumnRef{fields:["u","name"]} }
    │   └── ResTarget {
    │       name: "order_count",
    │       val: FuncCall{
    │           funcname: ["count"],
    │           args: [ColumnRef{fields:["o","id"]}],
    │           agg_star: false
    │       }
    │   }
    │]
    ├── fromClause: [
    │   JoinExpr {
    │       jointype: JOIN_LEFT,
    │       larg: RangeVar{relname:"users", alias:"u"},
    │       rarg: RangeVar{relname:"orders", alias:"o"},
    │       quals: A_Expr{
    │           kind: AEXPR_OP,
    │           name: ["="],
    │           lexpr: ColumnRef{fields:["u","id"]},
    │           rexpr: ColumnRef{fields:["o","user_id"]}
    │       }
    │   }
    │]
    ├── whereClause: A_Expr {
    │   kind: AEXPR_OP,
    │   name: ["="],
    │   lexpr: ColumnRef{fields:["u","status"]},
    │   rexpr: A_Const{sval:"active"}
    │}
    ├── groupClause: [
    │   ColumnRef{fields:["u","id"]},
    │   ColumnRef{fields:["u","name"]}
    │]
    ├── havingClause: A_Expr {
    │   kind: AEXPR_OP,
    │   name: [">"],
    │   lexpr: FuncCall{funcname:["count"], args:[ColumnRef{...}]},
    │   rexpr: A_Const{ival:5}
    │}
    ├── sortClause: [
    │   SortBy {
    │       node: ColumnRef{fields:["order_count"]},
    │       sortby_dir: SORTBY_DESC
    │   }
    │]
    └── limitCount: A_Const{ival:10}
```

---

## 附录：文件位置索引

| 功能 | 文件路径 |
|------|----------|
| 词法分析器 | `src/postgres/src_backend_parser_scan.c` |
| 语法分析器 | `src/postgres/src_backend_parser_gram.c` |
| 解析器驱动 | `src/postgres/src_backend_parser_parser.c` |
| 节点定义 | `src/postgres/include/nodes/parsenodes.h` |
| 表达式节点 | `src/postgres/include/nodes/primnodes.h` |
| 基础节点 | `src/postgres/include/nodes/nodes.h` |
| 节点标签 | `src/postgres/include/nodes/nodetags.h` |
| libpg_query 解析 | `src/pg_query_parse.c` |
| JSON 序列化 | `src/pg_query_outfuncs_json.c` |
| Protobuf 序列化 | `src/pg_query_outfuncs_protobuf.c` |
| Protobuf 定义 | `protobuf/pg_query.proto` |
| 公共 API | `pg_query.h` |
