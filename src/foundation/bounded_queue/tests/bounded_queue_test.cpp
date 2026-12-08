#include <allocation_failure.hpp>
#include <wiola/foundation/bounded_queue.hpp>

#include <gtest/gtest.h>

#include <memory>

namespace wiola::core {
namespace {

TEST(BoundedQueue, EmptyAndFullAdmissionPreserveOwnership)
{
    BoundedQueue<std::unique_ptr<int>, 1> queue;
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(queue.capacity(), 1);
    EXPECT_FALSE(queue.try_pop());
    auto first = std::make_unique<int>(1);
    EXPECT_TRUE(queue.try_push(std::move(first)));
    EXPECT_FALSE(first);
    EXPECT_TRUE(queue.full());
    auto second = std::make_unique<int>(2);
    EXPECT_FALSE(queue.try_push(std::move(second)));
    ASSERT_TRUE(second);
    EXPECT_EQ(*second, 2);
    auto taken = queue.try_pop();
    ASSERT_TRUE(taken);
    EXPECT_EQ(**taken, 1);
    EXPECT_TRUE(queue.empty());
}

TEST(BoundedQueue, WraparoundKeepsFifoOrderAndCapacity)
{
    BoundedQueue<int, 3> queue;
    EXPECT_TRUE(queue.try_push(-2));
    EXPECT_TRUE(queue.try_push(-1));
    EXPECT_EQ(queue.try_pop(), -2);
    EXPECT_TRUE(queue.try_push(0));
    EXPECT_TRUE(queue.try_push(1));
    EXPECT_EQ(queue.try_pop(), -1);
    EXPECT_EQ(queue.try_pop(), 0);
    EXPECT_EQ(queue.try_pop(), 1);

    for (int batch = 0; batch < 10; ++batch) {
        for (int index = 0; index < 3; ++index)
            EXPECT_TRUE(queue.try_push(batch * 3 + index));
        EXPECT_EQ(queue.size(), 3);
        EXPECT_FALSE(queue.try_push(100));
        for (int index = 0; index < 3; ++index)
            EXPECT_EQ(queue.try_pop(), batch * 3 + index);
        EXPECT_EQ(queue.size(), 0);
    }
}

TEST(BoundedQueue, SlotsDoNotRequireDefaultConstructionOrCopying)
{
    struct Value {
        Value() = delete;

        explicit Value(int number) noexcept
            : number{number}
        {
        }

        Value(Value&&) noexcept = default;
        Value(const Value&) = delete;
        int number;
    };

    BoundedQueue<Value, 2> queue;
    EXPECT_TRUE(queue.try_push(Value{42}));
    auto taken = queue.try_pop();
    ASSERT_TRUE(taken);
    EXPECT_EQ(taken->number, 42);
}

TEST(BoundedQueue, MovingAndClearingRetireOnlyTheOwnedValues)
{
    auto value = std::make_shared<int>(42);
    const std::weak_ptr<int> observed{value};
    BoundedQueue<std::shared_ptr<int>, 2> original;
    EXPECT_TRUE(original.try_push(std::move(value)));
    BoundedQueue<std::shared_ptr<int>, 2> moved{std::move(original)};
    EXPECT_TRUE(original.empty());
    EXPECT_FALSE(observed.expired());
    BoundedQueue<std::shared_ptr<int>, 2> destination;
    auto previous = std::make_shared<int>(9);
    const std::weak_ptr<int> replaced{previous};
    EXPECT_TRUE(destination.try_push(std::move(previous)));
    destination = std::move(moved);
    EXPECT_TRUE(moved.empty());
    EXPECT_TRUE(replaced.expired());
    auto& alias = destination;
    destination = std::move(alias);
    EXPECT_EQ(destination.size(), 1);
    destination.clear();
    EXPECT_TRUE(observed.expired());
}

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST(BoundedQueue, ConstructionHandoffAndTeardownDoNotAllocate)
{
    auto value = std::make_unique<int>(42);
    bool admitted{};
    int result{};
    {
        const wiola::testing::AllocationFailure failure{0};
        BoundedQueue<std::unique_ptr<int>, 4> queue;
        admitted = queue.try_push(std::move(value));
        BoundedQueue<std::unique_ptr<int>, 4> moved{std::move(queue)};
        result = **moved.try_pop();
        moved.clear();
    }
    EXPECT_TRUE(admitted);
    EXPECT_EQ(result, 42);
}
#endif

} // namespace
} // namespace wiola::core
