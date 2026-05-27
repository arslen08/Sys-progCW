#include "../include/ast.hpp"
#include "../include/string_pool.hpp"
#include <iostream>

static int passed = 0;
static int failed = 0;

#define CHECK(expr)                                                         \
    do {                                                                    \
        if (expr) {                                                         \
            ++passed;                                                       \
        } else {                                                            \
            ++failed;                                                       \
            std::cerr << "FAIL: " << #expr << " (" << __FILE__             \
                      << ":" << __LINE__ << ")\n";                         \
        }                                                                   \
    } while (0)

void test_literals() {
    auto i = std::make_unique<IntLiteralNode>();
    i->value = 42;
    CHECK(i->value == 42);

    auto s = std::make_unique<StringLiteralNode>();
    s->value = StringPool::instance().intern("hello");
    CHECK(*s->value == "hello");
}

void test_column_ref() {
    auto c = std::make_unique<ColumnRefNode>();
    c->table  = "users";
    c->column = "id";
    CHECK(c->table  == "users");
    CHECK(c->column == "id");

    auto c2 = std::make_unique<ColumnRefNode>();
    c2->column = "name";
    CHECK(c2->table.empty());
}

void test_binary_op() {
    auto left    = std::make_unique<ColumnRefNode>(); left->column = "age";
    auto right   = std::make_unique<IntLiteralNode>(); right->value = 18;
    auto node    = std::make_unique<BinaryOpNode>();
    node->op     = BinaryOpNode::Op::GT;
    node->left   = std::move(left);
    node->right  = std::move(right);

    CHECK(node->op == BinaryOpNode::Op::GT);
    CHECK(dynamic_cast<ColumnRefNode*>(node->left.get())   != nullptr);
    CHECK(dynamic_cast<IntLiteralNode*>(node->right.get()) != nullptr);
}

void test_between() {
    auto col    = std::make_unique<ColumnRefNode>(); col->column = "price";
    auto lo     = std::make_unique<IntLiteralNode>(); lo->value = 10;
    auto hi     = std::make_unique<IntLiteralNode>(); hi->value = 100;
    auto node   = std::make_unique<BetweenNode>();
    node->expr  = std::move(col);
    node->lower = std::move(lo);
    node->upper = std::move(hi);

    CHECK(dynamic_cast<ColumnRefNode*>(node->expr.get())    != nullptr);
    CHECK(dynamic_cast<IntLiteralNode*>(node->lower.get())->value == 10);
    CHECK(dynamic_cast<IntLiteralNode*>(node->upper.get())->value == 100);
}

void test_like() {
    auto col     = std::make_unique<ColumnRefNode>(); col->column = "name";
    auto node    = std::make_unique<LikeNode>();
    node->expr   = std::move(col);
    node->pattern = "Al.*";

    CHECK(node->pattern == "Al.*");
    CHECK(dynamic_cast<ColumnRefNode*>(node->expr.get()) != nullptr);
}

void test_logical() {
    auto lhs   = std::make_unique<BinaryOpNode>();
    lhs->op    = BinaryOpNode::Op::EQ;
    lhs->left  = std::make_unique<ColumnRefNode>();
    lhs->right = std::make_unique<IntLiteralNode>();

    auto rhs   = std::make_unique<BinaryOpNode>();
    rhs->op    = BinaryOpNode::Op::LT;
    rhs->left  = std::make_unique<ColumnRefNode>();
    rhs->right = std::make_unique<IntLiteralNode>();

    auto node   = std::make_unique<LogicalNode>();
    node->op    = LogicalNode::Op::AND;
    node->left  = std::move(lhs);
    node->right = std::move(rhs);

    CHECK(node->op == LogicalNode::Op::AND);
    CHECK(dynamic_cast<BinaryOpNode*>(node->left.get())  != nullptr);
    CHECK(dynamic_cast<BinaryOpNode*>(node->right.get()) != nullptr);
}

void test_create_database() {
    auto node  = std::make_unique<CreateDatabaseNode>();
    node->name = "mydb";
    CHECK(node->name == "mydb");
    CHECK(dynamic_cast<ASTNode*>(node.get()) != nullptr);
}

void test_drop_database() {
    auto node  = std::make_unique<DropDatabaseNode>();
    node->name = "mydb";
    CHECK(node->name == "mydb");
}

void test_use_database() {
    auto node  = std::make_unique<UseDatabaseNode>();
    node->name = "mydb";
    CHECK(node->name == "mydb");
}

void test_create_table() {
    ColumnDefNode col1;
    col1.name    = "id";
    col1.type    = ColType::INT;
    col1.indexed = true;
    col1.notNull = true;

    ColumnDefNode col2;
    col2.name    = "name";
    col2.type    = ColType::STRING;
    col2.notNull = true;

    ColumnDefNode col3;
    col3.name         = "score";
    col3.type         = ColType::INT;
    col3.defaultValue = "0";

    auto node         = std::make_unique<CreateTableNode>();
    node->table.db    = "mydb";
    node->table.table = "users";
    node->columns.push_back(col1);
    node->columns.push_back(col2);
    node->columns.push_back(col3);

    CHECK(node->columns.size()    == 3);
    CHECK(node->columns[0].indexed == true);
    CHECK(node->columns[0].notNull == true);
    CHECK(node->columns[1].type   == ColType::STRING);
    CHECK(node->columns[2].defaultValue.has_value());
    CHECK(node->columns[2].defaultValue.value() == "0");
    CHECK(node->table.db    == "mydb");
    CHECK(node->table.table == "users");
}

void test_drop_table() {
    auto node         = std::make_unique<DropTableNode>();
    node->table.db    = "mydb";
    node->table.table = "users";
    CHECK(node->table.db    == "mydb");
    CHECK(node->table.table == "users");
}

void test_insert() {
    auto node         = std::make_unique<InsertNode>();
    node->table.table = "users";
    node->columns     = {"id", "name"};

    std::vector<Value> row1 = {Value::makeInt(1), Value::makeString("Alice")};
    std::vector<Value> row2 = {Value::makeInt(2), Value::makeString("Bob")};
    node->rows.push_back(row1);
    node->rows.push_back(row2);

    CHECK(node->rows.size()    == 2);
    CHECK(node->columns.size() == 2);
    CHECK(node->rows[0][0].asInt()    == 1);
    CHECK(node->rows[0][1].asString() == "Alice");
    CHECK(node->rows[1][0].asInt()    == 2);
    CHECK(node->rows[1][1].asString() == "Bob");
}

void test_select_star() {
    SelectColumnNode col; col.isStar = true;
    auto node         = std::make_unique<SelectNode>();
    node->table.table = "users";
    node->columns.push_back(col);

    CHECK(node->columns.size()     == 1);
    CHECK(node->columns[0].isStar  == true);
    CHECK(node->where              == nullptr);
}

void test_select_with_alias_and_where() {
    SelectColumnNode c1; c1.name = "id";
    SelectColumnNode c2; c2.name = "name"; c2.alias = "n";

    auto col  = std::make_unique<ColumnRefNode>(); col->column = "id";
    auto val  = std::make_unique<IntLiteralNode>(); val->value  = 5;
    auto cond = std::make_unique<BinaryOpNode>();
    cond->op    = BinaryOpNode::Op::GEQ;
    cond->left  = std::move(col);
    cond->right = std::move(val);

    auto node         = std::make_unique<SelectNode>();
    node->table.table = "users";
    node->columns     = {c1, c2};
    node->where       = std::move(cond);

    CHECK(node->columns[1].alias.has_value());
    CHECK(node->columns[1].alias.value() == "n");
    CHECK(node->where != nullptr);
    CHECK(dynamic_cast<BinaryOpNode*>(node->where.get())->op == BinaryOpNode::Op::GEQ);
}

void test_select_aggregate() {
    SelectColumnNode c;  c.name  = "age"; c.aggregate  = SelectColumnNode::Aggregate::AVG;
    SelectColumnNode c2; c2.name = "id";  c2.aggregate = SelectColumnNode::Aggregate::COUNT;

    auto node         = std::make_unique<SelectNode>();
    node->table.table = "users";
    node->columns     = {c, c2};

    CHECK(node->columns[0].aggregate == SelectColumnNode::Aggregate::AVG);
    CHECK(node->columns[1].aggregate == SelectColumnNode::Aggregate::COUNT);
}

void test_update() {
    auto val = std::make_unique<StringLiteralNode>(); val->value = StringPool::instance().intern("Bob");
    auto node         = std::make_unique<UpdateNode>();
    node->table.table = "users";
    node->assignments.emplace_back("name", std::move(val));

    auto col  = std::make_unique<ColumnRefNode>(); col->column = "id";
    auto lit  = std::make_unique<IntLiteralNode>(); lit->value  = 1;
    auto cond = std::make_unique<BinaryOpNode>();
    cond->op    = BinaryOpNode::Op::EQ;
    cond->left  = std::move(col);
    cond->right = std::move(lit);
    node->where = std::move(cond);

    CHECK(node->assignments.size()    == 1);
    CHECK(node->assignments[0].first  == "name");
    CHECK(*dynamic_cast<StringLiteralNode*>(node->assignments[0].second.get())->value == "Bob");
    CHECK(node->where != nullptr);
}

void test_delete() {
    auto col  = std::make_unique<ColumnRefNode>(); col->column = "id";
    auto lit  = std::make_unique<IntLiteralNode>(); lit->value  = 99;
    auto cond = std::make_unique<BinaryOpNode>();
    cond->op    = BinaryOpNode::Op::EQ;
    cond->left  = std::move(col);
    cond->right = std::move(lit);

    auto node         = std::make_unique<DeleteNode>();
    node->table.table = "users";
    node->where       = std::move(cond);

    CHECK(node->where != nullptr);
    CHECK(dynamic_cast<BinaryOpNode*>(node->where.get())->op == BinaryOpNode::Op::EQ);
}

int main() {
    test_literals();
    test_column_ref();
    test_binary_op();
    test_between();
    test_like();
    test_logical();
    test_create_database();
    test_drop_database();
    test_use_database();
    test_create_table();
    test_drop_table();
    test_insert();
    test_select_star();
    test_select_with_alias_and_where();
    test_select_aggregate();
    test_update();
    test_delete();

    std::cout << "\nРезультат: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
