#include "commands.hpp"

#include <random>

namespace orderbook::bench {

std::vector<Command> generateCommands(std::uint32_t seed, std::size_t count) {
  std::mt19937 rng(seed);
  std::discrete_distribution<int> operation({48, 47, 2, 3});  // same order as Operation
  std::bernoulli_distribution isBuy(0.5);
  std::uniform_int_distribution<Price> buyPrice(100, 650);
  std::uniform_int_distribution<Price> sellPrice(450, 1'000);
  std::uniform_int_distribution<Quantity> quantity(1, 20);

  OrderId nextId = 1;
  std::vector<OrderId> openIds;  // limit orders not cancelled yet, some may be filled

  const auto takeRandomOpenId = [&] {
    std::uniform_int_distribution<std::size_t> index(0, openIds.size() - 1);
    OrderId& chosen = openIds[index(rng)];

    const OrderId id = chosen;
    chosen = openIds.back();
    openIds.pop_back();

    return id;
  };

  std::vector<Command> commands;
  commands.reserve(count);

  for (std::size_t i = 0; i < count; ++i) {
    const Side side = isBuy(rng) ? Side::Buy : Side::Sell;
    const Price p = side == Side::Buy ? buyPrice(rng) : sellPrice(rng);
    const Quantity q = quantity(rng);

    auto op = static_cast<Operation>(operation(rng));
    if (op == Operation::Cancel && openIds.empty()) op = Operation::Limit;

    const OrderId id = op == Operation::Cancel ? takeRandomOpenId() : nextId++;
    if (op == Operation::Limit) openIds.push_back(id);

    commands.push_back({op, side, id, p, q});
  }

  return commands;
}

void execute(OrderBook& book, const Command& command) {
  switch (command.operation) {
    case Operation::Limit:
      book.addOrder(command.id, command.side, command.price, command.quantity);
      break;
    case Operation::Cancel:
      book.cancelOrder(command.id);
      break;
    case Operation::Market:
      book.addMarketOrder(command.id, command.side, command.quantity);
      break;
    case Operation::Ioc:
      book.addIocOrder(command.id, command.side, command.price, command.quantity);
      break;
  }
}

}  // namespace orderbook::bench
