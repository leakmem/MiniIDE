#include <iostream>
#include <vector>

int main()
{
    const std::vector<int> values = { 12, 24, 36, 48 };
    int sum = 0;

    for (int value : values)
        sum += value;

    std::cout << "Hello from MiniIDE!\n";
    std::cout << "Sum: " << sum << '\n';
    return 0;
}
