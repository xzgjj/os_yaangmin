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
#include <../headers/algorithm.h>

// shared with BST
rbtree_node_interface default_i_rbt_node;
rb_tree_t *bst_construct_keystr(char *str);
int internal_tree_compare(uint64_t a, uint64_t b, rbtree_node_interface *i_node, int is_rbt);
void bst_internal_setchild(uint64_t parent, uint64_t child,
    child_t direction,
    rbtree_node_interface *i_node);
void bst_internal_replace(uint64_t victim, uint64_t node,
    rbtree_internal_t *tree,
    rbtree_node_interface *i_node);
void rbt_internal_verify(rbtree_internal_t *tree,
    rbtree_node_interface *i_node, int is_rbt);

// 4 kinds of rotations
// 通过调整树结构维持红黑树的平衡性质
static uint64_t rbt_internal_rotate(uint64_t n, uint64_t p, uint64_t g,
    rbtree_internal_t *tree,
    rbtree_node_interface *i_node)
{
    // 参数校验：树结构必须有效，且提供更新根节点的函数
    assert(tree != NULL);
    assert(tree->update_root != NULL);
    // 验证节点接口满足必要操作（非空检查、比较、父子关系）
    rbt_validate_interface(i_node,
        IRBT_CHECKNULL | IRBT_COMPARE | IRBT_PARENT | IRBT_LEFT | IRBT_RIGHT);

    // 断言：节点n、p、g均非空（NULL节点）
    assert(i_node->is_null_node(n) == 0);
    assert(i_node->is_null_node(p) == 0);
    assert(i_node->is_null_node(g) == 0);

    // 断言：p是n的父节点，g是p的父节点（保证层级关系）
    assert(i_node->compare_nodes(p, i_node->get_parent(n)) == 0);
    assert(i_node->compare_nodes(g, i_node->get_parent(p)) == 0);

    // 获取当前节点及父、祖父的左右子节点
    uint64_t n_left = i_node->get_leftchild(n);
    uint64_t n_right = i_node->get_rightchild(n);
    uint64_t p_left = i_node->get_leftchild(p);
    uint64_t p_right = i_node->get_rightchild(p);
    uint64_t g_left = i_node->get_leftchild(g);
    uint64_t g_right = i_node->get_rightchild(g);

    // 根据p是g的左/右子节点分两大类处理
    if (i_node->compare_nodes(g_left, p) == 0) { // p是g的左子节点（左孙结构）
        if (i_node->compare_nodes(p_left, n) == 0) { // n是p的左子节点（LL情况）
            // 旋转前：g的左子树为p，p的左子树为n
            // 旋转后：p成为g的新父节点，g成为p的右子节点
            bst_internal_replace(g, p, tree, i_node);  // 用p替换g在树中的位置
            bst_internal_setchild(p, g, RIGHT_CHILD, i_node); // p右连g
            bst_internal_setchild(g, p_right, LEFT_CHILD, i_node); // g左连原p的右子树
            return p; // 返回新的子树根节点p
        }
        else { // n是p的右子节点（LR情况）
            // 旋转前：g的左子树为p，p的右子树为n
            // 旋转后：n成为g的新父节点，p和g分别成为n的左右子节点
            bst_internal_replace(g, n, tree, i_node);  // 用n替换g的位置
            bst_internal_setchild(n, p, LEFT_CHILD, i_node);  // n左连p
            bst_internal_setchild(n, g, RIGHT_CHILD, i_node); // n右连g
            bst_internal_setchild(p, n_left, RIGHT_CHILD, i_node); // p右连n的左子树
            bst_internal_setchild(g, n_right, LEFT_CHILD, i_node); // g左连n的右子树
            return n; // 返回新的子树根节点n
        }
    }
    else { // p是g的右子节点（右孙结构）
        if (i_node->compare_nodes(p_left, n) == 0) { // n是p的左子节点（RL情况）
            // 旋转前：g的右子树为p，p的左子树为n
            // 旋转后：n成为g的新父节点，g和p分别成为n的左右子节点
            bst_internal_replace(g, n, tree, i_node);  // 用n替换g的位置
            bst_internal_setchild(n, g, LEFT_CHILD, i_node);  // n左连g
            bst_internal_setchild(n, p, RIGHT_CHILD, i_node); // n右连p
            bst_internal_setchild(g, n_left, RIGHT_CHILD, i_node); // g右连n的左子树
            bst_internal_setchild(p, n_right, LEFT_CHILD, i_node); // p左连n的右子树
            return n; // 返回新的子树根节点n
        }
        else { // n是p的右子节点（RR情况）
            // 旋转前：g的右子树为p，p的右子树为n
            // 旋转后：p成为g的新父节点，g成为p的左子节点
            bst_internal_replace(g, p, tree, i_node);  // 用p替换g的位置
            bst_internal_setchild(p, g, LEFT_CHILD, i_node);  // p左连g
            bst_internal_setchild(g, p_left, RIGHT_CHILD, i_node); // g右连原p的左子树
            return p; // 返回新的子树根节点p
        }
    }
}


void rbt_internal_insert(rbtree_internal_t *tree,
    rbtree_node_interface *i_node,
    uint64_t node_id)
{
    // 验证红黑树结构体有效
    if (tree == NULL)
    {
        return;
    }

    // 确保更新根节点的回调函数已注册
    assert(tree->update_root != NULL);

    // 验证节点操作接口完整性（必须实现空节点检查、比较、父子关系、颜色、键值）
    rbt_validate_interface(i_node,
        IRBT_CHECKNULL | IRBT_COMPARE | IRBT_PARENT |
        IRBT_LEFT | IRBT_RIGHT | IRBT_COLOR | IRBT_KEY);

    // 确认待插入节点不在树中（防止重复插入）
    assert(i_node->is_null_node(node_id) == 0);

    uint64_t x = node_id;

    // 初始化新节点为红色（遵循红黑树插入策略：红色节点不会破坏黑高度）
    i_node->set_color(x, COLOR_RED);
    i_node->set_parent(x, NULL_ID);
    i_node->set_leftchild(x, NULL_ID);
    i_node->set_rightchild(x, NULL_ID);

    // 若树为空，新节点直接作为根节点并设为黑色
    bst_internal_insert(tree, i_node, x);

    uint64_t n = x;
    // 1 自底向上修复红黑树性质（双红违规修复）
    while (1)
    {
        rb_color_t n_color = i_node->get_color(n);

        uint64_t p = i_node->get_parent(n);
        // 2 父节点存在（非根节点）
        if (i_node->is_null_node(p) == 0)
        {
            rb_color_t p_color = i_node->get_color(p);

            assert(n_color == COLOR_RED);  // 新插入节点必为红色
            if (p_color == COLOR_BLACK)
            {
                // 3 父节点为黑色，无违规，修复完成
                return;
            }
            else
            {
                //4  父节点为红色，违反"无连续红色节点"性质
                // 此时祖父节点必存在且为黑色（红黑树性质保证）
                uint64_t g = i_node->get_parent(p);
                assert(i_node->is_null_node(g) == 0);
                assert(i_node->get_color(g) == COLOR_BLACK);

                // 执行旋转操作重构子树（根据插入位置选择LR/RR旋转）
                uint64_t r_root = rbt_internal_rotate(n, p, g, tree, i_node);

                // 重新着色以修复双红违规
                i_node->set_color(g, COLOR_BLACK);  // g祖父降为黑色
                i_node->set_color(p, COLOR_BLACK);  // p父亲升为黑色
                i_node->set_color(n, COLOR_BLACK);  // 当前节点变为黑色
                i_node->set_color(r_root, COLOR_RED);  // 旋转后的根为红色

                n = r_root;  // 继续向上检查更高层的双红违规
                continue;
            }
        }
        else
        {
            // 节点为根节点，必须设为黑色以满足性质5
            i_node->set_color(n, COLOR_BLACK);
            return;
        }
    }
}

// 红黑树删除调整辅助函数 - 获取双黑节点的相关亲属节点进行平衡调整。
static void rbt_get_psnf(rbtree_internal_t *tree,
    rbtree_node_interface *i_node,
    uint64_t db,
    uint64_t *p, uint64_t *s, uint64_t *n, uint64_t *f)
    {
    // db   - double black node (待平衡节点，可能为NULL)
    // p    - db的父节点（输出参数）
    // s    - db的兄弟节点（输出参数）
    // n    - db的近侄子节点（与db同侧的兄弟子节点，输出参数）
    // f    - db的远侄子节点（与db异侧的兄弟子节点，输出参数）

    // 处理db为NULL的情况：可能源于BST删除直接调用，或旋转后仍为NULL
    if (i_node->is_null_node(db) == 1)
    {
        if (i_node->is_null_node(*p) == 1)
        {
            return;  // 父节点也为空，无需继续
        }
        // db为NULL有两种情况：
        //  1.刚被BST删除调用，此时db为NULL（初始状态）
        //2. 修复过程中Case0x7旋转后，原db节点位置变为NULL（中间状态）
    }
    else
    {
        // db非空（浮起修复阶段），通过父指针获取父节点
        *p = i_node->get_parent(db);
    }

    // 若父节点为空，db为根节点，无需平衡
    if (*p == NULL_ID)
    {
        assert(i_node->is_null_node(db) == 0);
        assert(i_node->compare_nodes(db, tree->root) == 0);
        return;
    }

    // 获取父节点的左右孩子
    uint64_t p_left = i_node->get_leftchild(*p);
    uint64_t p_right = i_node->get_rightchild(*p);
    child_t p_db = LEFT_CHILD;

    // 确定db是父节点的左孩子还是右孩子，并找到兄弟节点s
    if (i_node->compare_nodes(db, p_left) == 0)
    {
        *s = p_right;  // db是左孩子，兄弟是右孩子
        p_db = LEFT_CHILD;
    }
    else
    {
        assert(i_node->compare_nodes(db, p_right) == 0);
        *s = p_left;   // db是右孩子，兄弟是左孩子
        p_db = RIGHT_CHILD;
    }

    // 兄弟节点s必须存在（红黑树性质保证）
    assert(i_node->is_null_node(*s) == 0);

    // 获取兄弟节点的左右孩子
    uint64_t s_left = i_node->get_leftchild(*s);
    uint64_t s_right = i_node->get_rightchild(*s);

    // 根据db的位置确定近侄子n和远侄子f
    if (p_db == LEFT_CHILD)
    {
        // db是左孩子：(p, db, (s, n, f))
        *n = s_left;  // 近侄子：兄弟的左孩子
        *f = s_right; // 远侄子：兄弟的右孩子
    }
    else
    {
        // db是右孩子：(p, (s, f, n), db)
        *n = s_right; // 近侄子：兄弟的右孩子
        *f = s_left;  // 远侄子：兄弟的左孩子
    }
    // n和f可能为NULL（叶子节点情况），符合红黑树删除场景
}

// 红黑树内部删除函数
void rbt_internal_delete(rbtree_internal_t *tree,
    rbtree_node_interface *i_node, 
    uint64_t node_id)
{
    // 双黑节点初始为NULL（表示删除后可能产生的双黑情况）
    uint64_t db = NULL_ID;
    uint64_t p;  // 父节点
    uint64_t s;  // 兄弟节点
    uint64_t n;  // 近侄子节点（兄弟节点的近子节点）
    uint64_t f;  // 远侄子节点（兄弟节点的远子节点）

    // 调用BST删除方法（会检查tree和i_node）
    bst_internal_delete(tree, i_node, node_id, 1, &p);

    // db可能是根节点，此时p为空
    // 根节点的双黑不需要处理，会自动转换为单黑
    if (i_node->is_null_node(p) == 1)
    {
        return;
    }

    // 重新平衡双黑节点（直到db不再是根节点）
    while (i_node->compare_nodes(db, tree->root) != 0)
    {
        // 初始时db=NULL，p有效，所以计算基于p而非db
        rbt_get_psnf(tree, i_node, db, &p, &s, &n, &f);
        
        // n和f可能为空，例如：
        // (p, db, (s, n, f)) = (B, #, (B, #, #))
        // 空节点颜色视为黑色
        rb_color_t p_color = i_node->get_color(p);
        rb_color_t s_color = i_node->get_color(s);
        rb_color_t n_color = i_node->get_color(n);
        rb_color_t f_color = i_node->get_color(f);

        // 编码颜色状态：COLOR_BLACK=0, COLOR_RED=1
        // 将四种颜色（取反后）组合为4位二进制数
        int psnf_color = 
            ((!p_color) << 3) | ((!s_color) << 2) |
            ((!n_color) << 1) | (!f_color);

        switch (psnf_color)
        {
            case 0xF:
                // 情况1：父、兄、侄子全黑
                db = p;  // 双黑上移
                i_node->set_color(s, COLOR_RED);  // 兄弟变红
                continue;  // 继续循环处理（所有可能情况）
            case 0xB:
                // 情况2：兄弟是p,s,n,f中唯一的红节点
                rbt_internal_rotate(f, s, p, tree, i_node);  // 旋转
                i_node->set_color(s, COLOR_BLACK);  // 兄弟变黑
                i_node->set_color(p, COLOR_RED);    // 父变红
                // db不变（仍可能为NULL），p仍是db的父节点
                continue;  // 继续下一次迭代（转为0x4-0x7情况）
            case 0x7:
                // 情况3：父是p,s,n,f中唯一的红节点
                i_node->set_color(p, COLOR_BLACK);  // 父变黑
                i_node->set_color(s, COLOR_RED);    // 兄弟变红
                break;  // 完成调整
            case 0x4:
            case 0x5:
            case 0xC:
            case 0xD:
                // 情况4：近侄子n为红（远侄子f可能红可能黑）
                rbt_internal_rotate(n, s, p, tree, i_node);  // 旋转
                i_node->set_color(p, COLOR_BLACK);  // 父变黑
                i_node->set_color(s, COLOR_BLACK);  // 兄弟变黑
                i_node->set_color(n, p_color);      // n继承原父节点颜色
                break;  // 完成调整
            case 0x6:
            case 0xE:
                // 情况5：近侄子n黑、远侄子f红
                rbt_internal_rotate(f, s, p, tree, i_node);  // 旋转
                i_node->set_color(p, COLOR_BLACK);  // 父变黑
                i_node->set_color(s, p_color);      // 兄弟继承原父节点颜色
                i_node->set_color(f, COLOR_BLACK);  // 远侄子变黑
                break;  // 完成调整
            default:
                assert(0);  // 不应出现的状态
                break;
        }
        break;  // 调整完成，退出循环
    }
}

/*======================================*/
/*      Default Implementation          */
/*======================================*/

rb_tree_t *rbt_construct()
{
    return bst_construct();
}

// build binary tree
static int color_tree_dfs(rb_node_t *n, char *color, int index)
{
    if (n == NULL)
    {
        assert(color[index] == '#');
        return index;
    }

    if (color[index] == 'R')
    {
        n->color = COLOR_RED;
    }
    else if (color[index] == 'B')
    {
        n->color = COLOR_BLACK;
    }

    index = color_tree_dfs(n->left, color, index + 1);
    index = color_tree_dfs(n->right, color, index + 1);

    return index;
}

rb_tree_t *rbt_construct_keystr(char *tree, char *color)
{
    rb_tree_t *t = bst_construct_keystr(tree);

    if (t == NULL)
    {
        return NULL;
    }

    uint64_t root_id = t->root;
    if (default_i_rbt_node.is_null_node(root_id) == 1)
    {
        return t;
    }

    // root is not NULL
    // color the red-black tree
    rb_node_t *root_ptr = (rb_node_t *)root_id;
    int index = color_tree_dfs(root_ptr, color, 0);
    assert(index == strlen(color) - 1);

    return t;
}

void rbt_free(rb_tree_t *tree)
{
    bst_free(tree);
}

void rbt_add(rb_tree_t *tree, uint64_t key)
{
    rb_node_t *n = (rb_node_t *)default_i_rbt_node.construct_node();
    n->key = key;

    rbt_insert(tree, n);
}

void rbt_insert(rb_tree_t *tree, rb_node_t *node)
{
    rbt_internal_insert(&(tree->base), &default_i_rbt_node, (uint64_t)node);
}

void rbt_remove(rb_tree_t *tree, uint64_t key)
{
    rb_node_t *node = rbt_find(tree, key);
    if (node == NULL)
    {
        return;
    }
    rbt_delete(tree, node);
}

void rbt_delete(rb_tree_t *tree, rb_node_t *node)
{
    rbt_internal_delete(&(tree->base), &default_i_rbt_node, (uint64_t)node);
}

rb_node_t *rbt_find(rb_tree_t *tree, uint64_t key)
{
    return bst_find(tree, key);
}

rb_node_t *rbt_find_succ(rb_tree_t *tree, uint64_t key)
{
    return bst_find_succ(tree, key);
}

int rbt_compare(rb_tree_t *a, rb_tree_t *b)
{
    if (a == NULL && b == NULL)
    {
        return 1;
    }
    if (a == NULL || b == NULL)
    {
        return 0;
    }
    
    return internal_tree_compare(a->root, b->root, &default_i_rbt_node, 1);
}

void rbt_rotate(rb_node_t *n, rb_node_t *p, rb_node_t *g, rb_tree_t *tree)
{
    rbt_internal_rotate((uint64_t)n, (uint64_t)p, (uint64_t)g, &tree->base, &default_i_rbt_node);
}

void rbt_verify(rb_tree_t *tree)
{
    rbt_internal_verify(&tree->base, &default_i_rbt_node, 1);
}
