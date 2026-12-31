// Unrelated submission: singly linked list operations
#include <iostream>

struct ListNode {
  int value;
  ListNode* next;
};

ListNode* pushFront(ListNode* head, int value) {
  ListNode* node = new ListNode{value, head};
  return node;
}

int countNodes(const ListNode* head) {
  int count = 0;
  while (head != nullptr) {
    ++count;
    head = head->next;
  }
  return count;
}

void destroyList(ListNode* head) {
  while (head != nullptr) {
    ListNode* next = head->next;
    delete head;
    head = next;
  }
}

int main() {
  ListNode* list = nullptr;
  list = pushFront(list, 10);
  list = pushFront(list, 20);
  list = pushFront(list, 30);
  std::cout << "Nodes: " << countNodes(list) << "\n";
  destroyList(list);
  return 0;
}
