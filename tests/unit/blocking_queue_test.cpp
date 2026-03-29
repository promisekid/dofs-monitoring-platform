#include <thread>

#include <gtest/gtest.h>

#include "blocking_queue.h"

TEST(BlockingQueueTest, PushThenPopReturnsValue) {
  dofs::common::BlockingQueue<int> queue;
  queue.push(42);

  int value = 0;
  ASSERT_TRUE(queue.pop(value));
  EXPECT_EQ(value, 42);
}

TEST(BlockingQueueTest, CloseUnblocksWaitingConsumer) {
  dofs::common::BlockingQueue<int> queue;
  bool popped = true;

  std::thread worker([&queue, &popped] {
    int value = 0;
    popped = queue.pop(value);
  });

  queue.close();
  worker.join();
  EXPECT_FALSE(popped);
}
