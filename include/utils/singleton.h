/**
 * @file singleton.h
 * @brief Meyer's Singleton CRTP 基类
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-06-25
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 */
#pragma once

namespace xsim::utils {

/**
 * @brief Meyer's Singleton — CRTP 单例模式基类
 *
 * 利用 C++11 局部静态变量线程安全特性（Magic Statics），
 * 确保多线程环境下只创建一个实例，程序结束时自动销毁。
 *
 * @tparam T 派生类类型
 *
 * 使用:
 * @code
 * class MyManager : public Singleton<MyManager> {
 *     friend class Singleton<MyManager>;
 * private:
 *     MyManager() = default;
 * };
 * @endcode
 */
template <class T>
class Singleton {
public:
    Singleton(const Singleton &) = delete;
    Singleton &operator=(const Singleton &) = delete;
    Singleton(Singleton &&) = delete;
    Singleton &operator=(Singleton &&) = delete;

    /// 获取单例实例
    static T &get_instance()
    {
        static T instance;
        return instance;
    }

protected:
    Singleton() = default;
    ~Singleton() = default;
};

} // namespace xsim::utils
