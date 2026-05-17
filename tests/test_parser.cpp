#include "../include/parser.hpp"
#include "../include/lexer.hpp"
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

static NodePtr parse(const std::string& input) {
    return Parser(Lexer(input).tokenize()).parse();
}

void test_create_database() {
    auto node = parse("CREATE DATABASE mydb;");
    auto* n   = dynamic_cast<CreateDatabaseNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->name == "mydb");
}

void test_drop_database() {
    auto node = parse("DROP DATABASE mydb;");
    auto* n   = dynamic_cast<DropDatabaseNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->name == "mydb");
}

void test_use_database() {
    auto node = parse("USE mydb;");
    auto* n   = dynamic_cast<UseDatabaseNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->name == "mydb");
}

void test_create_table_basic() {
    auto node = parse("CREATE TABLE users (id INT NOT_NULL, name STRING);");
    auto* n   = dynamic_cast<CreateTableNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->table.table        == "users");
    CHECK(n->columns.size()     == 2);
    CHECK(n->columns[0].name    == "id");
    CHECK(n->columns[0].type    == ColType::INT);
    CHECK(n->columns[0].notNull == true);
    CHECK(n->columns[1].name    == "name");
    CHECK(n->columns[1].type    == ColType::STRING);
}

void test_create_table_indexed() {
    auto node = parse("CREATE TABLE users (id INT INDEXED);");
    auto* n   = dynamic_cast<CreateTableNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->columns[0].indexed == true);
    CHECK(n->columns[0].notNull == true);
}

void test_create_table_default() {
    auto node = parse("CREATE TABLE users (score INT DEFAULT 0);");
    auto* n   = dynamic_cast<CreateTableNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->columns[0].defaultValue.has_value());
    CHECK(n->columns[0].defaultValue.value() == "0");
}

void test_create_table_with_db_prefix() {
    auto node = parse("CREATE TABLE mydb.users (id INT);");
    auto* n   = dynamic_cast<CreateTableNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->table.db    == "mydb");
    CHECK(n->table.table == "users");
}

void test_drop_table() {
    auto node = parse("DROP TABLE users;");
    auto* n   = dynamic_cast<DropTableNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->table.table == "users");
}

void test_insert_single_row() {
    auto node = parse("INSERT INTO users (id, name) VALUES (1, \"Alice\");");
    auto* n   = dynamic_cast<InsertNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->table.table     == "users");
    CHECK(n->columns.size()  == 2);
    CHECK(n->rows.size()     == 1);
    CHECK(n->rows[0][0].getInt()    == 1);
    CHECK(n->rows[0][1].getString() == "Alice");
}

void test_insert_multiple_rows() {
    auto node = parse("INSERT INTO users (id, name) VALUES (1, \"Alice\"), (2, \"Bob\");");
    auto* n   = dynamic_cast<InsertNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->rows.size()            == 2);
    CHECK(n->rows[1][0].getInt()    == 2);
    CHECK(n->rows[1][1].getString() == "Bob");
}

void test_insert_with_null() {
    auto node = parse("INSERT INTO users (id, name) VALUES (1, NULL);");
    auto* n   = dynamic_cast<InsertNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->rows[0][1].isNull() == true);
}

void test_select_star() {
    auto node = parse("SELECT * FROM users;");
    auto* n   = dynamic_cast<SelectNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->columns.size()    == 1);
    CHECK(n->columns[0].isStar == true);
    CHECK(n->table.table       == "users");
    CHECK(n->where             == nullptr);
}

void test_select_columns_with_alias() {
    auto node = parse("SELECT (id, name AS n) FROM users;");
    auto* n   = dynamic_cast<SelectNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->columns.size()           == 2);
    CHECK(n->columns[0].name          == "id");
    CHECK(n->columns[1].name          == "name");
    CHECK(n->columns[1].alias.has_value());
    CHECK(n->columns[1].alias.value() == "n");
}

void test_select_aggregate() {
    auto node = parse("SELECT (SUM(score), COUNT(id)) FROM users;");
    auto* n   = dynamic_cast<SelectNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->columns[0].aggregate == SelectColumnNode::Aggregate::SUM);
    CHECK(n->columns[0].name      == "score");
    CHECK(n->columns[1].aggregate == SelectColumnNode::Aggregate::COUNT);
}

void test_select_where_eq() {
    auto node = parse("SELECT * FROM users WHERE id == 1;");
    auto* n   = dynamic_cast<SelectNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->where != nullptr);
    auto* w = dynamic_cast<BinaryOpNode*>(n->where.get());
    CHECK(w != nullptr);
    CHECK(w->op == BinaryOpNode::Op::EQ);
    CHECK(dynamic_cast<ColumnRefNode*>(w->left.get())->column  == "id");
    CHECK(dynamic_cast<IntLiteralNode*>(w->right.get())->value == 1);
}

void test_select_where_between() {
    auto node = parse("SELECT * FROM users WHERE age BETWEEN 18 AND 30;");
    auto* n   = dynamic_cast<SelectNode*>(node.get());
    CHECK(n != nullptr);
    auto* w = dynamic_cast<BetweenNode*>(n->where.get());
    CHECK(w != nullptr);
    CHECK(dynamic_cast<ColumnRefNode*>(w->expr.get())->column  == "age");
    CHECK(dynamic_cast<IntLiteralNode*>(w->lower.get())->value == 18);
    CHECK(dynamic_cast<IntLiteralNode*>(w->upper.get())->value == 30);
}

void test_select_where_like() {
    auto node = parse("SELECT * FROM users WHERE name LIKE \"Al.*\";");
    auto* n   = dynamic_cast<SelectNode*>(node.get());
    CHECK(n != nullptr);
    auto* w = dynamic_cast<LikeNode*>(n->where.get());
    CHECK(w != nullptr);
    CHECK(dynamic_cast<ColumnRefNode*>(w->expr.get())->column == "name");
    CHECK(w->pattern == "Al.*");
}

void test_select_where_and() {
    auto node = parse("SELECT * FROM users WHERE age > 18 AND age < 30;");
    auto* n   = dynamic_cast<SelectNode*>(node.get());
    auto* w   = dynamic_cast<LogicalNode*>(n->where.get());
    CHECK(w != nullptr);
    CHECK(w->op == LogicalNode::Op::AND);
    CHECK(dynamic_cast<BinaryOpNode*>(w->left.get())  != nullptr);
    CHECK(dynamic_cast<BinaryOpNode*>(w->right.get()) != nullptr);
}

void test_select_where_or() {
    auto node = parse("SELECT * FROM users WHERE id == 1 OR id == 2;");
    auto* w   = dynamic_cast<LogicalNode*>(
                    dynamic_cast<SelectNode*>(node.get())->where.get());
    CHECK(w != nullptr);
    CHECK(w->op == LogicalNode::Op::OR);
}

void test_select_where_parens_change_priority() {
    auto node = parse("SELECT * FROM users WHERE (id == 1 OR id == 2) AND age > 18;");
    auto* w   = dynamic_cast<LogicalNode*>(
                    dynamic_cast<SelectNode*>(node.get())->where.get());
    CHECK(w != nullptr);
    CHECK(w->op == LogicalNode::Op::AND);
    auto* left = dynamic_cast<LogicalNode*>(w->left.get());
    CHECK(left != nullptr);
    CHECK(left->op == LogicalNode::Op::OR);
}

void test_update() {
    auto node = parse("UPDATE users SET name = \"Bob\" WHERE id == 1;");
    auto* n   = dynamic_cast<UpdateNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->table.table          == "users");
    CHECK(n->assignments.size()   == 1);
    CHECK(n->assignments[0].first == "name");
    CHECK(n->where != nullptr);
}

void test_delete() {
    auto node = parse("DELETE FROM users WHERE id == 1;");
    auto* n   = dynamic_cast<DeleteNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->table.table == "users");
    CHECK(n->where != nullptr);
    auto* w = dynamic_cast<BinaryOpNode*>(n->where.get());
    CHECK(w->op == BinaryOpNode::Op::EQ);
}

void test_delete_no_where() {
    auto node = parse("DELETE FROM users;");
    auto* n   = dynamic_cast<DeleteNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->where == nullptr);
}

void test_unknown_command_throws() {
    bool threw = false;
    try { parse("TRUNCATE users;"); } catch (const ParseError&) { threw = true; }
    CHECK(threw);
}

void test_missing_semicolon_throws() {
    bool threw = false;
    try { parse("USE mydb"); } catch (const ParseError&) { threw = true; }
    CHECK(threw);
}

void test_multiline_query() {
    auto node = parse("SELECT *\nFROM users\nWHERE id == 1;");
    auto* n   = dynamic_cast<SelectNode*>(node.get());
    CHECK(n != nullptr);
    CHECK(n->table.table == "users");
}

int main() {
    test_create_database();
    test_drop_database();
    test_use_database();
    test_create_table_basic();
    test_create_table_indexed();
    test_create_table_default();
    test_create_table_with_db_prefix();
    test_drop_table();
    test_insert_single_row();
    test_insert_multiple_rows();
    test_insert_with_null();
    test_select_star();
    test_select_columns_with_alias();
    test_select_aggregate();
    test_select_where_eq();
    test_select_where_between();
    test_select_where_like();
    test_select_where_and();
    test_select_where_or();
    test_select_where_parens_change_priority();
    test_update();
    test_delete();
    test_delete_no_where();
    test_unknown_command_throws();
    test_missing_semicolon_throws();
    test_multiline_query();

    std::cout << "\nРезультат: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
