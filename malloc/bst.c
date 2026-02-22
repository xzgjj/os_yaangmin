/* BCST - Introduction to Computer Systems
 * Author:      yangminz@outlook.com
 * Github:      https://github.com/yangminz/bcst_csapp
 * Bilibili:    https://space.bilibili.com/4564101
 * Zhihu:       https://www.zhihu.com/people/zhao-yang-min
 * This project (code repository and videos) is exclusively owned by yangminz 
 * and shall not be used for commercial and profitting purpose 
 * without yangminz's permission.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "../headers/algorithm.h"
#include "../headers/common.h"
#include "../headers/color.h"

void rbt_validate_interface(rbtree_node_interface *i_node,//接口验证函数
    uint64_t flags)
{
    assert(i_node != NULL);

    if ((flags & IRBT_CONSTRUCT) != 0)
    {
        assert(i_node->construct_node != NULL);
    }

    if ((flags & IRBT_DESTRUCT) != 0)
    {
        assert(i_node->destruct_node != NULL);
    }

    if ((flags & IRBT_CHECKNULL) != 0)
    {
        assert(i_node->is_null_node != NULL);
    }

    if ((flags & IRBT_COMPARE) != 0)
    {
        assert(i_node->compare_nodes != NULL);
    }

    if ((flags & IRBT_PARENT) != 0)
    {
        assert(i_node->get_parent != NULL);
        assert(i_node->set_parent != NULL);
    }

    if ((flags & IRBT_LEFT) != 0)
    {
        assert(i_node->get_leftchild != NULL);
        assert(i_node->set_leftchild != NULL);
    }

    if ((flags & IRBT_RIGHT) != 0)
    {
        assert(i_node->get_rightchild != NULL);
        assert(i_node->set_rightchild != NULL);
    }

    if ((flags & IRBT_COLOR) != 0)
    {
        assert(i_node->get_color != NULL);
        assert(i_node->set_color != NULL);
    }

    if ((flags & IRBT_KEY) != 0)
    {
        assert(i_node->get_key != NULL);
        assert(i_node->set_key != NULL);
    }
}

void bst_internal_setchild(uint64_t parent, uint64_t child, // 设置子节点方向
    child_t direction,
    rbtree_node_interface *i_node)
{
    rbt_validate_interface(i_node,
        IRBT_COMPARE | IRBT_LEFT | IRBT_RIGHT);

    switch (direction)
    {
        case LEFT_CHILD:
            i_node->set_leftchild(parent, child);// 通过接口将parent的左子节点设为child
            if (i_node->is_null_node(child) == 0)
            {
                i_node->set_parent(child, parent);
            }
            break;
        case RIGHT_CHILD:
            i_node->set_rightchild(parent, child);// 设置右子节点（逻辑同左子节点）
            if (i_node->is_null_node(child) == 0)
            {
                i_node->set_parent(child, parent);
            }
            break;
        default:
            assert(0);
    }
}

void bst_internal_replace(uint64_t victim, uint64_t node, // 替换节点
    rbtree_internal_t *tree,
    rbtree_node_interface *i_node)
{
    rbt_validate_interface(i_node,//// 验证接口支持必要操作：比较、空检查、父子关系读写
        IRBT_COMPARE | IRBT_CHECKNULL | IRBT_PARENT | IRBT_LEFT | IRBT_RIGHT);

    assert(i_node->is_null_node(victim) == 0); // 断言：victim和根节点必须是非空节点
    assert(i_node->is_null_node(tree->root) == 0);

    uint64_t v_parent = i_node->get_parent(victim); // 获取victim的父节点
    if (i_node->compare_nodes(tree->root, victim) == 0)// 检查victim是否为根节点
    {
        // victim is root
        assert(i_node->is_null_node(v_parent) == 1);// 情况1: victim是根节点
        tree->update_root(tree, node);
        i_node->set_parent(node, NULL_ID);// 新根节点的父节点设为空
        return;
    }
    else
    {
        // victim has parent// 获取父节点的左右子节点
        uint64_t v_parent_left = i_node->get_leftchild(v_parent);
        uint64_t v_parent_right = i_node->get_rightchild(v_parent);

        if (i_node->compare_nodes(v_parent_left, victim) == 0)
        {
            // victim is the left child of its parent// victim是父节点的左子节点
            bst_internal_setchild(v_parent, node, LEFT_CHILD, i_node);
            return;
        }
        else if (i_node->compare_nodes(v_parent_right, victim) == 0)
        {
            // victim is the right child of its parent
            bst_internal_setchild(v_parent, node, RIGHT_CHILD, i_node);
            return;
        }
        else
        {
            assert(0);
        }
    }
}

void bst_internal_insert(rbtree_internal_t *tree,  //插入操作
    rbtree_node_interface *i_node, 
    uint64_t node_id)
{
    if (tree == NULL)  // 检查树指针是否为空，如果是则直接返回
    {
        return;
    }
    assert(tree->update_root != NULL); // 断言确保树的更新根节点函数不为空

    // 验证节点接口的有效性，检查必要的函数指针是否都已实现
    // 包括：空节点检查、父节点设置、左右子节点设置、颜色设置、键值获取
    rbt_validate_interface(i_node,
        IRBT_CHECKNULL | IRBT_PARENT | IRBT_LEFT | IRBT_RIGHT | IRBT_COLOR | IRBT_KEY);

    assert(i_node->is_null_node(node_id) == 0); // 断言要插入的节点不是空节点

    uint64_t x = node_id;
    if (i_node->is_null_node(tree->root) == 1)  // 情况1：树为空（根节点为空）
    {
        i_node->set_parent(x, NULL_ID);   // 设置新节点的父节点为空
        i_node->set_leftchild(x, NULL_ID);    // 设置左右子节点为空
        i_node->set_rightchild(x, NULL_ID);
        // for RBT
        i_node->set_color(x, COLOR_BLACK);   // 红黑树特性：根节点必须是黑色 0

        tree->update_root(tree, x);   // 更新树的根节点为新插入的节点
        return;
    }
    
    // 情况2：树非空，从根节点开始查找插入位置
    uint64_t p = tree->root;
    uint64_t x_key = i_node->get_key(x);

    while (i_node->is_null_node(p) == 0) //1 
    {
        uint64_t p_key = i_node->get_key(p);

        if (x_key < p_key) // 2 如果新节点键值小于当前节点键值，向左子树查找
        {
            uint64_t p_left = i_node->get_leftchild(p);

            if (i_node->is_null_node(p_left) == 1) //3 如果左子节点为空，则在此处插入
            {
                // insert node to p->left 将新节点设置为当前节点的左子节点
                bst_internal_setchild(p, x, LEFT_CHILD, i_node);
                return;
            }
            else
            {
                p = p_left;  // 继续向左子树深入
            }
        }
        else // if (n_key >= p_key)
        {
            uint64_t p_right = i_node->get_rightchild(p);

            if (i_node->is_null_node(p_right) == 1)
            {
                // insert node to p->left
                bst_internal_setchild(p, x, RIGHT_CHILD, i_node);
                return;
            }
            else
            {
                p = p_right;
            }
        }
    }
}

void bst_internal_delete(rbtree_internal_t *tree,   //删除操作
    rbtree_node_interface *i_node, 
    uint64_t node_id, int is_rbt,
    uint64_t *db_parent)
{
    *db_parent = NULL_ID;  // 初始化双黑节点的父节点为NULL（用于红黑树删除调整）

    if (tree == NULL)  //空树直接返回
    {
        return;
    }
    assert(tree->update_root != NULL); // 断言树有更新根节点的函数
    rbt_validate_interface(i_node,        // 验证节点接口的函数指针是否完整
        IRBT_CHECKNULL | IRBT_PARENT | IRBT_LEFT | IRBT_RIGHT | IRBT_COLOR | IRBT_KEY);

    if (i_node->is_null_node(tree->root) == 1)   // 如果树为空，直接返回
    {
        // nothing to delete
        return;
    }

    if (i_node->is_null_node(node_id) == 1)  // 如果要删除的节点是空节点，直接返回
    {
        // delete a null
        return;
    }

    uint64_t x = node_id;                          // 将要删除的节点记为x
    uint64_t x_left = i_node->get_leftchild(x);    // 获取x的左右子节点
    uint64_t x_right = i_node->get_rightchild(x);  // 检查左右子节点是否为空

    int is_x_left_null = i_node->is_null_node(x_left);
    int is_x_right_null = i_node->is_null_node(x_right);

    if (is_x_left_null == 1 && is_x_right_null == 1)   // 情况1：叶子节点无左子树且无右子树
    {
        // case 1: leaf node: (x,#,#)   1 x是叶子节点：
        if (is_rbt == 1)
        {
            // check the color of the deleted node
            rb_color_t x_color = i_node->get_color(x);

            if (x_color == COLOR_BLACK)   //2  如果删除的黑色节点，会产生双黑问题
            {
                // null is double black  空节点变为双黑节点
                // report double black node to RBT 向红黑树删除算法报告双黑节点
                // may report NULL to RBT delete 可能向RBT删除报告NULL（当x是根节点时）
                // then x is the root node, no db rebalancing 记录双黑节点的父节点用于后续调整
                *db_parent = i_node->get_parent(x);  
            }
        }

        bst_internal_replace(x, NULL_ID, tree, i_node);  // 用空节点替换x
        return;
    }
    else if (is_x_left_null == 1 || is_x_right_null == 1)  // 情况2：只有一个非空子节点
    {
        // case 2: only one null child
        // (x,y,#) or (x,#,y)
        if (is_rbt == 1)
        {
            assert(i_node->get_color(x) == COLOR_BLACK); // 在红黑树中，只有一个子节点的节点必须是黑色
        }

        // the only non-null sub-tree 找到唯一的非空子树
        uint64_t y = NULL_ID;

        if (is_x_left_null == 0)  // 确定唯一的非空子节点
        {
            y = x_left;     // 左子节点存在
        }
        else if (is_x_right_null == 0)
        {
            y = x_right;    // 右子节点存在
        }
        else
        {
            assert(0);      // 理论上不可能执行
        }

        if (is_rbt == 1)     // 红黑树处理：唯一子节点必须是红色叶子节点
        {
            // left child should be the red leaf node
            assert(i_node->get_color(y) == COLOR_RED);    // 子节点必须是红色
            assert(i_node->is_null_node(i_node->get_leftchild(y)) == 1);  // 无左孙
            assert(i_node->is_null_node(i_node->get_rightchild(y)) == 1); // 无右孙
            i_node->set_color(y, COLOR_BLACK);          // 提升的子节点变为黑色
        }

        bst_internal_replace(x, y, tree, i_node);
        return;
    }
    else
    {
        // case 3:  (x,A,B)有两个子节点 用后继节点替换，转化为前两种情况递归处理

        // check the n->right->left 检查右子节点的左子树（用于寻找后继节点）
        uint64_t x_right_left = i_node->get_leftchild(x_right);
        int is_x_right_left_null = i_node->is_null_node(x_right_left);

        // successor   后继节点（初始为右子节点）
        uint64_t s = x_right;

        // swap the position: x and successor  右子节点就是后继（无左子树）
        if (is_x_right_left_null == 1)
        {
            // 3.1: x.right is the successor  树结构：(x, A, (s, #, C))，其中s是x的右子节点
            // (x,A,(s,#,C))
            i_node->set_rightchild(x, NULL_ID);   // 断开x与s的连接
            i_node->set_parent(s, NULL_ID);        // 断开s的父指针   
            bst_internal_replace(x, s, tree, i_node);   // 用s替换x的位置
            // 调整子树关系：s继承x的左子树，x继承s的右子树
            bst_internal_setchild(s, x_left, LEFT_CHILD, i_node);     // s左子 = x左子
            bst_internal_setchild(x, i_node->get_rightchild(s), RIGHT_CHILD, i_node);   // x右子 = s的右子
            bst_internal_setchild(x, NULL_ID, LEFT_CHILD, i_node);     // x左子 = NULL
            bst_internal_setchild(s, x, RIGHT_CHILD, i_node);          // s右子 = x
        }
        else
        {
            // 3.2: x.right.left....left is the successor  后继在右子树的左子树深处
            s = x_right;
            uint64_t s_left = i_node->get_leftchild(s);
            while (i_node->is_null_node(s_left) == 0)  //33 在右子树中找最小节点（一路向左）
            {
                s = s_left;
                s_left = i_node->get_leftchild(s);
            }
            uint64_t s_parent = i_node->get_parent(s);    // 后继的父节点
            assert(i_node->is_null_node(s_parent) == 0);

            // swap
            bst_internal_setchild(x, i_node->get_rightchild(s), RIGHT_CHILD, i_node);  // x右子 = s的右子
            bst_internal_setchild(x, NULL_ID, LEFT_CHILD, i_node);    // x左子 = NULL（稍后由s继承）
            bst_internal_setchild(s, x_left, LEFT_CHILD, i_node);     // s左子 = x的左子树
            bst_internal_setchild(s, x_right, RIGHT_CHILD, i_node);

            bst_internal_replace(x, s, tree, i_node);                   // 用s替换x  
            bst_internal_setchild(s_parent, x, LEFT_CHILD, i_node);
        }

        if (is_rbt == 1)   // 红黑树处理：交换x和s的颜色（保持原位置颜色）
        {
            // swap node and successor color
            rb_color_t x_color = i_node->get_color(x);
            i_node->set_color(x, i_node->get_color(s));
            i_node->set_color(s, x_color);
        }

        // switch to case 1 and case 2 递归删除x（此时x最多只有一个子节点，转化为情况1或2）
        assert(i_node->is_null_node(x) == 0);
        assert(i_node->is_null_node(i_node->get_leftchild(x)) == 1);
        bst_internal_delete(tree, i_node, x, is_rbt, db_parent);

        return;
    }
}

uint64_t bst_internal_find(rbtree_internal_t *tree,  // 精确查找
    rbtree_node_interface *i_node, 
    uint64_t key)
{
    if (tree == NULL)   // 边界检查：如果树为空，直接返回空ID
    {
        return NULL_ID;
    }
    rbt_validate_interface(i_node,  // 验证节点接口的有效性（检查NULL、左右子节点、key访问方法）
        IRBT_CHECKNULL | IRBT_LEFT | IRBT_RIGHT | IRBT_KEY);

    if (i_node->is_null_node(tree->root) == 1) // 检查根节点是否为空（空树）
    {
        return NULL_ID;
    }
    
    uint64_t p = tree->root;  // 从根节点开始遍历

    while (i_node->is_null_node(p) == 0) // 1 循环查找直到到达叶子节点（空节点）
    {
        uint64_t p_key = i_node->get_key(p);

        if (key == p_key)
        {
            // return the first found key   找到匹配的key，返回当前节点
            // which is the most left node of equals
            return p;
        }
        else if (key < p_key)
        {
            p = i_node->get_leftchild(p); // 目标key小于当前节点key，向左子树移动
        }
        else // if (n_key > p_key)
        {
            p = i_node->get_rightchild(p);
        }
    }

    return NULL_ID;
}

// The returned node should have the key >= target key
uint64_t bst_internal_find_succ(rbtree_internal_t *tree,   // 后继查找
    rbtree_node_interface *i_node, 
    uint64_t key)
{
    if (tree == NULL)
    {
        return NULL_ID;
    }
    rbt_validate_interface(i_node,
        IRBT_CHECKNULL | IRBT_LEFT | IRBT_RIGHT | IRBT_KEY);

    if (i_node->is_null_node(tree->root) == 1)
    {
        return NULL_ID;
    }
    
    uint64_t p = tree->root;

    uint64_t successor = NULL_ID;
    // positive infinite. should be large enough
    uint64_t successor_key = 0x7FFFFFFFFFFFFFFF;

    while (i_node->is_null_node(p) == 0)
    {
        uint64_t p_key = i_node->get_key(p);

        if (key == p_key)
        {
            // return the first found key
            // which is the most left node of equals
            return p;
        }
        else if (key < p_key)
        {
            if (p_key <= successor_key)
            {
                // key < p_key <= successor_key
                // p is more close to target key than
                // the recorded successor
                successor = p;
                successor_key = p_key;
            }

            p = i_node->get_leftchild(p);
        }
        else // if (n_key > p_key)
        {
            p = i_node->get_rightchild(p);
        }
    }

    // if no node key >= target key, return NULL_ID
    return successor;
}

static void bst_internal_dfs_print(uint64_t node, rbtree_node_interface *i_node, int depth) // 递归打印
{
    rbt_validate_interface(i_node,
        IRBT_CHECKNULL | IRBT_LEFT | IRBT_RIGHT | IRBT_KEY | IRBT_COLOR);

    if (depth >= 10)
    {
        // meanless to print depth >= 10
        printf("*");
        return;
    }

    if (i_node->is_null_node(node) == 1)
    {
        printf("#");
        return;
    }

    if (i_node->get_color(node) == COLOR_RED)
    {
        printf("(0x%lx/%lu:"REDSTR("%lu")",", node, node, i_node->get_key(node));
    }
    else
    {
        printf("(0x%lx/%lu:%lu,", node, node, i_node->get_key(node));
    }

    bst_internal_dfs_print(i_node->get_leftchild(node), i_node, depth + 1);
    printf(",");
    bst_internal_dfs_print(i_node->get_rightchild(node), i_node, depth + 1);
    printf(")");
}

void bst_internal_print(uint64_t node, rbtree_node_interface *i_node)  // 打印树结构
{
    bst_internal_dfs_print(node, i_node, 0);
    printf("\n");
}

// For test use
// the format of string str:
// 1. NULL node - `#`
// 2. (root node key, left tree key, right tree key)
void internal_tree_construct_keystr(rbtree_internal_t *tree, rbtree_node_interface *i_node, char *str)
{
    assert(tree != NULL);
    assert(tree->update_root != NULL);
    rbt_validate_interface(i_node,
        IRBT_CHECKNULL | IRBT_COMPARE | IRBT_CONSTRUCT | 
        IRBT_PARENT | IRBT_LEFT | IRBT_RIGHT | IRBT_KEY | IRBT_COLOR);

    // a node on STACK, a LOCAL variable!
    // this is the sentinel to mark the unprocessed sub-tree
    // this node_id is different from NULL_ID, and should be 
    // different from all possibilities from node constructor
    uint64_t todo = 1;

    // pointer stack (at most 1K nodes) for node ids
    uint64_t stack[1000];
    int top = -1;

    int i = 0;
    while (i < strlen(str))
    {
        if (str[i] == '(')
        {
            // push the node as being processed
            top ++;
            
            uint64_t x = i_node->construct_node();
            i_node->set_parent(x, NULL_ID);
            i_node->set_leftchild(x, todo);
            i_node->set_rightchild(x, todo);

            // scan the value
            // (value,
            int j = i + 1;
            while ('0' <= str[j] && str[j] <= '9')
            {
                ++ j;
            }
            i_node->set_key(x, string2uint_range(str, i + 1, j - 1));

            // push to stack
            stack[top] = x;

            // move to next node
            i = j + 1;
            continue;
        }
        else if (str[i] == ')')
        {
            // pop the being processed node
            if (top == 0)
            {
                // pop root
                uint64_t first = stack[0];
                uint64_t first_left = i_node->get_leftchild(first);
                uint64_t first_right = i_node->get_rightchild(first);

                assert(i_node->compare_nodes(first_left, todo) != 0 &&
                    i_node->compare_nodes(first_right, todo) != 0);

                tree->update_root(tree, first);
                return;
            }

            // pop a non-root node
            uint64_t p = stack[top - 1];    // the parent of top
            uint64_t t = stack[top];        // the poped top - can be left or right child of parent

            // when pop top, its left & right subtree are all reduced
            assert(i_node->compare_nodes(t, todo) != 0 &&
                i_node->compare_nodes(t, todo) != 0);

            top --;

            // pop this node
            uint64_t p_left = i_node->get_leftchild(p);
            uint64_t p_right = i_node->get_rightchild(p);

            if (i_node->compare_nodes(p_left, todo) == 0)
            {
                // check left child of parent FIRST
                // it's not yet processed
                // thus top is parent's left child
                i_node->set_leftchild(p, t);
                i_node->set_parent(t, p);
                i ++;
                continue;
            }
            else if (i_node->compare_nodes(p_right, todo) == 0)
            {
                // check right child of parent THEN
                // left sub-tree has been reduced
                // but right sub-tree has not yet
                i_node->set_rightchild(p, t);
                i_node->set_parent(t, p);
                i ++;
                continue;
            }

            printf("node %lx:%lx is not having any unprocessed sub-tree\n  while %lx:%lx is redblack into it.\n",
                p, i_node->get_key(p), t, i_node->get_key(t));
            assert(0);
        }
        else if (str[i] == '#')
        {
            if (top < 0)
            {
                assert(strlen(str) == 1);
                return;
            }

            uint64_t top_id = stack[top];

            // push NULL node
            // pop NULL node
            if (i_node->compare_nodes(
                    i_node->get_leftchild(top_id),
                    todo) == 0)
            {
                // must check parent's left node first
                i_node->set_leftchild(top_id, NULL_ID);
                i ++;
                continue;
            }
            else if (i_node->compare_nodes(
                        i_node->get_rightchild(top_id),
                        todo) == 0)
            {
                // then check parent's right node
                i_node->set_rightchild(top_id, NULL_ID);
                i ++;
                continue;
            }

            printf("node %lx:(%lx) is not having any unprocessed sub-tree\n  while NULL is redblack into it.\n",
                top_id, i_node->get_key(top_id));
            assert(0);
        }
        else
        {
            // space, comma, new line
            i ++;
            continue;
        }
    }
}

// a and b are node ids  字符串构建
int internal_tree_compare(uint64_t a, uint64_t b, rbtree_node_interface *i_node, int is_rbt)
{
    rbt_validate_interface(i_node, 
        IRBT_CHECKNULL | IRBT_PARENT | IRBT_LEFT | IRBT_RIGHT | IRBT_COLOR | IRBT_KEY);

    int is_a_null = i_node->is_null_node(a);
    int is_b_null = i_node->is_null_node(b);

    if (is_a_null == 1 && is_b_null == 1)
    {
        return 1;
    }

    if (is_a_null == 1 || is_b_null == 1)
    {
        return 0;
    }

    // both not NULL
    if (i_node->get_key(a) == i_node->get_key(b))
    {
        uint64_t a_p = i_node->get_parent(a);
        uint64_t b_p = i_node->get_parent(b);

        int is_ap_null = i_node->is_null_node(a_p);
        int is_bp_null = i_node->is_null_node(b_p);

        if (is_ap_null != is_bp_null)
        {
            return 0;
        }

        if (is_ap_null == 0)
        {
            uint64_t ap_key = i_node->get_key(a_p);
            uint64_t bp_key = i_node->get_key(b_p);

            if (ap_key != bp_key)
            {
                return 0;
            }
        }

        if (is_rbt == 0)
        {
            return  internal_tree_compare(i_node->get_leftchild(a), i_node->get_leftchild(b), i_node, is_rbt) && 
                    internal_tree_compare(i_node->get_rightchild(a), i_node->get_rightchild(b), i_node, is_rbt);
        }
        else if (is_rbt == 1)
        {
            // red-black tree needs to compare the node color
            if (i_node->get_color(a) == i_node->get_color(b))
            {
                return  internal_tree_compare(i_node->get_leftchild(a), i_node->get_leftchild(b), i_node, is_rbt) && 
                        internal_tree_compare(i_node->get_rightchild(a), i_node->get_rightchild(b), i_node, is_rbt);
            }
        }
        assert(0);
    }

    return 0;
}


/*-------------------------------------------------------------------------------------------------------------------*/

static void rbt_verify_dfs(uint64_t p,    //递归验证树的DFS函数
    uint64_t *black_height, 
    uint64_t *key_min, uint64_t *key_max,
    rbtree_node_interface *i_node,
    int is_rbt)
{
    rbt_validate_interface(i_node, 
        IRBT_CHECKNULL | IRBT_COMPARE | IRBT_PARENT | IRBT_LEFT | IRBT_RIGHT | IRBT_COLOR | IRBT_KEY);

    if (i_node->is_null_node(p) == 1)
    {
        *black_height = 0;
        *key_min = 0xFFFFFFFFFFFFFFFF;
        *key_max = 0;
        return;
    }

    uint64_t p_left = i_node->get_leftchild(p);
    uint64_t p_right = i_node->get_rightchild(p);
    rb_color_t p_color = i_node->get_color(p);
    uint64_t p_key = i_node->get_key(p);

    uint64_t p_left_bh = 0xFFFFFFFFFFFFFFFF;
    uint64_t p_left_key_min = 0xFFFFFFFFFFFFFFFF;
    uint64_t p_left_key_max = 0xFFFFFFFFFFFFFFFF;
    rbt_verify_dfs(p_left, &p_left_bh, &p_left_key_min, &p_left_key_max, i_node, is_rbt);

    uint64_t p_right_bh = 0xFFFFFFFFFFFFFFFF;
    uint64_t p_right_key_min = 0xFFFFFFFFFFFFFFFF;
    uint64_t p_right_key_max = 0xFFFFFFFFFFFFFFFF;
    rbt_verify_dfs(p_right, &p_right_bh, &p_right_key_min, &p_right_key_max, i_node, is_rbt);

    if (is_rbt == 1)
    {
        // check color and black height - RBT only
        assert(p_left_bh == p_right_bh);
        if (p_color == COLOR_RED)
        {
            assert(i_node->get_color(p_left) == COLOR_BLACK);
            assert(i_node->get_color(p_right) == COLOR_BLACK);
            *black_height = p_left_bh;
        }
        else if (p_color == COLOR_BLACK)
        {
            *black_height = p_left_bh + 1;
        }
        else
        {
            assert(0);
        }
    }

    // check key - BST & RBT
    *key_min = p_key;
    *key_max = p_key;
    if (i_node->is_null_node(p_left) == 0)
    {
        assert(p_left_key_max <= p_key);
        *key_min = p_left_key_min;
    }

    if (i_node->is_null_node(p_right) == 0)
    {
        assert(p_key <= p_right_key_min);
        *key_max = p_right_key_max;
    }
}

void rbt_internal_verify(rbtree_internal_t *tree,       //对外暴露的验证接口
    rbtree_node_interface *i_node, int is_rbt)
{
    if (tree == NULL)
    {
        return;
    }
    rbt_validate_interface(i_node, 
        IRBT_CHECKNULL | IRBT_COLOR);

    uint64_t root = tree->root;
    if (i_node->is_null_node(root) == 1)
    {
        // empty tree
        return;
    }

    if (is_rbt == 1)
    {
        // assert root is black
        assert(i_node->get_color(root) == COLOR_BLACK);
    }

    uint64_t tree_bh = 0;
    uint64_t tree_min = 0xFFFFFFFFFFFFFFFF;
    uint64_t tree_max = 0;
    rbt_verify_dfs(root, &tree_bh, &tree_min, &tree_max, i_node, is_rbt);
}

/*======================================*/
/*      Default Implementation          */
/*======================================*/

// Implementation of the binary search tree node access

static int is_null_node(uint64_t node_id)   //
{
    if (node_id == NULL_ID)
    {
        return 1;
    }
    return 0;
}

static uint64_t construct_node()  //比较两个节点是否相同
{
    rb_node_t *node = malloc(sizeof(rb_node_t));
    if (node != NULL)
    {
        node->parent = NULL;
        node->left = NULL;
        node->right = NULL;
        node->color = COLOR_BLACK;
        node->key = 0;
        node->value = 0;

        return (uint64_t) node;
    }
    return NULL_ID;
}

static int destruct_node(uint64_t node_id)   //释放节点内存
{
    if (is_null_node(node_id) == 1)
    {
        return 0;
    }

    rb_node_t *ptr = (rb_node_t *)node_id;
    if (ptr != NULL)
    {
        free(ptr);
    }

    return 1;
}

static int compare_nodes(uint64_t first, uint64_t second)  //分配并初始化新节点（默认颜色为黑色）
{
    return !(first == second);
}

static uint64_t get_parent(uint64_t node_id)  //获取/设置父节点
{
    if (is_null_node(node_id) == 1)
    {
        return NULL_ID;
    }
    return (uint64_t)(((rb_node_t *)node_id)->parent);
}

static int set_parent(uint64_t node_id, uint64_t parent_id)
{
    if (is_null_node(node_id) == 1)
    {
        return 0;
    }
    *(uint64_t *)&(((rb_node_t *)node_id)->parent) = parent_id;
    return 1;
}

static uint64_t get_leftchild(uint64_t node_id)  //获取/设置左子节点
{
    if (is_null_node(node_id) == 1)
    {
        return NULL_ID;
    }
    return (uint64_t)(((rb_node_t *)node_id)->left);
}

static int set_leftchild(uint64_t node_id, uint64_t left_id)
{
    if (is_null_node(node_id) == 1)
    {
        return 0;
    }
    *(uint64_t *)&(((rb_node_t *)node_id)->left) = left_id;
    return 1;
}

static uint64_t get_rightchild(uint64_t node_id)
{
    if (is_null_node(node_id) == 1)
    {
        return NULL_ID;
    }
    return (uint64_t)(((rb_node_t *)node_id)->right);
}

static int set_rightchild(uint64_t node_id, uint64_t right_id)
{
    if (is_null_node(node_id) == 1)
    {
        return 0;
    }
    *(uint64_t *)&(((rb_node_t *)node_id)->right) = right_id;
    return 1;
}

static rb_color_t get_color(uint64_t node_id)     //获取/设置节点颜色
{
    if (is_null_node(node_id) == 1)
    {
        return COLOR_BLACK;
    }
    return ((rb_node_t *)node_id)->color;
}

static int set_color(uint64_t node_id, rb_color_t color)
{
    if (is_null_node(node_id) == 1)
    {
        return 0;
    }
    ((rb_node_t *)node_id)->color = color;
    return 1;
}

static uint64_t get_key(uint64_t node_id)  //获取/设置键值
{
    if (is_null_node(node_id) == 1)
    {
        return NULL_ID;
    }
    return ((rb_node_t *)node_id)->key;
}

static int set_key(uint64_t node_id, uint64_t key)
{
    if (is_null_node(node_id) == 1)
    {
        return 0;
    }
    ((rb_node_t *)node_id)->key = key;
    return 1;
}

static uint64_t get_value(uint64_t node_id)   //获取/设置节点值
{
    if (is_null_node(node_id) == 1)
    {
        return NULL_ID;
    }
    return ((rb_node_t *)node_id)->value;
}

static int set_value(uint64_t node_id, uint64_t value)
{
    if (is_null_node(node_id) == 1)
    {
        return 0;
    }
    ((rb_node_t *)node_id)->value = value;
    return 1;
}

// shared with red-black tree
rbtree_node_interface default_i_rbt_node =
{
    .construct_node = &construct_node,
    .destruct_node = &destruct_node,
    .is_null_node = &is_null_node,
    .compare_nodes = &compare_nodes,
    .get_parent = &get_parent,
    .set_parent = &set_parent,
    .get_leftchild = &get_leftchild,
    .set_leftchild = &set_leftchild,
    .get_rightchild = &get_rightchild,
    .set_rightchild = &set_rightchild,
    .get_color = &get_color,
    .set_color = &set_color,
    .get_key = &get_key,
    .set_key = &set_key,
    .get_value = &get_value,
    .set_value = &set_value,
};


// child class of base class
static int update_root(rbtree_internal_t *this, uint64_t new_root)
{
    if (this == NULL)
    {
        return 0;
    }
    this->root = new_root;
    return 1;
}

//
//  The exposed interfaces
//

// constructor and destructor
rb_tree_t *bst_construct()         //创建新的BST树
{
    rb_tree_t *tree = malloc(sizeof(rb_tree_t));
    tree->root = NULL_ID;
    tree->update_root = &update_root;
    return tree;
}

// for test use
rb_tree_t *bst_construct_keystr(char *str)  //从字符串构建BST
{
    rb_tree_t *tree = bst_construct();
    internal_tree_construct_keystr(&(tree->base), &default_i_rbt_node, str);
    return tree;
}

void bst_print(rb_node_t *node)
{
    bst_internal_print((uint64_t)node, &default_i_rbt_node);
}

static void bst_destruct_subtree(uint64_t root)  //递归释放子树
{
    if (default_i_rbt_node.is_null_node(root) == 1)
    {
        return;
    }

    // (sub)root is not null
    // free its left and right childs
    bst_destruct_subtree(default_i_rbt_node.get_leftchild(root));
    bst_destruct_subtree(default_i_rbt_node.get_rightchild(root));

    // free the (sub)root node
    default_i_rbt_node.destruct_node(root);

    return;
}

void bst_free(rb_tree_t *tree)
{
    if (tree == NULL)
    {
        return;
    }

    // remove the tree from root
    bst_destruct_subtree(tree->root);

    // finally, free the struct for tree
    free(tree);
}

void bst_add(rb_tree_t *tree, uint64_t key)   //添加新键值
{
    rb_node_t *n = (rb_node_t *)default_i_rbt_node.construct_node();
    n->key = key;

    bst_internal_insert(&(tree->base), &default_i_rbt_node, (uint64_t)n);
}

void bst_insert(rb_tree_t *tree, rb_node_t *node)  //插入已存在的节点
{
    bst_internal_insert(&(tree->base), &default_i_rbt_node, (uint64_t)node);
}

void bst_remove(rb_tree_t *tree, uint64_t key)   //通过键值删除节点
{
    rb_node_t *node = bst_find(tree, key);
    if (node == NULL)
    {
        return;
    }
    bst_delete(tree, node);
}

void bst_delete(rb_tree_t *tree, rb_node_t *node)  //删除指定节点
{
    uint64_t db_parent;
    bst_internal_delete(&(tree->base), &default_i_rbt_node, (uint64_t)node, 0, &db_parent);
}

rb_node_t *bst_find(rb_tree_t *tree, uint64_t key)  //查找指定键值的节点
{
    uint64_t node_id = bst_internal_find(&(tree->base), &default_i_rbt_node, key);

    if (default_i_rbt_node.is_null_node(node_id) == 1)
    {
        return NULL;
    }

    return (rb_node_t *)node_id;
}

rb_node_t *bst_find_succ(rb_tree_t *tree, uint64_t key)  //查找指定键值的后继节点
{
    uint64_t node_id = bst_internal_find_succ(&(tree->base), &default_i_rbt_node, key);

    if (default_i_rbt_node.is_null_node(node_id) == 1)
    {
        return NULL;
    }

    return (rb_node_t *)node_id;
}

int bst_compare(rb_tree_t *a, rb_tree_t *b)  //比较两棵树是否相同
{
    if (a == NULL && b == NULL)
    {
        return 1;
    }
    if (a == NULL || b == NULL)
    {
        return 0;
    }
    
    return internal_tree_compare(a->root, b->root, &default_i_rbt_node, 0);
}

void bst_validate(rb_tree_t *tree)  //验证BST性质
{
    rbt_internal_verify(&tree->base, &default_i_rbt_node, 0);
}