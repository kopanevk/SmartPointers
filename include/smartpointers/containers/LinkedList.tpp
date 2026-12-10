#include <stdexcept>
#include "LinkedList.h"

template <class T>
struct LinkedList<T>::Node {
    T data;
    UnqPtr<Node> next;
    Node(const T& value)
        : data(value), next() {
    }
};

template <class T>
LinkedList<T>::LinkedList()
    : head_(), tail_(nullptr), length_(0) {
}

template <class T>
LinkedList<T>::LinkedList(const T* items, int count)
    : LinkedList() {
    if (count < 0)
        throw std::invalid_argument("Count cannot be negative");
    if (items == nullptr && count > 0)
        throw std::invalid_argument("Items cannot be null");
    for (int i = 0; i < count; ++i)
        Append(items[i]);
}

template <class T>
LinkedList<T>::LinkedList(const LinkedList<T>& other)
    : LinkedList() {
    Node* current = other.head_.Get();
    while (current != nullptr) {
        Append(current->data);
        current = current->next.Get();
    }
}

template <class T>
LinkedList<T>::LinkedList(LinkedList<T>&& other) noexcept
    : head_(std::move(other.head_)), tail_(other.tail_), length_(other.length_) {
    other.tail_ = nullptr;
    other.length_ = 0;
}

template <class T>
LinkedList<T>& LinkedList<T>::operator=(const LinkedList<T>& other) {
    if (this != &other) {
        LinkedList<T> incoming(other);
        Swap(incoming);
    }
    return *this;
}

template <class T>
LinkedList<T>& LinkedList<T>::operator=(LinkedList<T>&& other) noexcept {
    if (this != &other) {
        LinkedList<T> incoming(std::move(other));
        Swap(incoming);
    }
    return *this;
}

template <class T>
LinkedList<T>::~LinkedList() {
    Clear();
}

template <class T>
void LinkedList<T>::CheckIndex(int index) const {
    if (index < 0 || index >= length_)
        throw std::out_of_range("Index is out of range");
}

template <class T>
typename LinkedList<T>::Node* LinkedList<T>::GetNode(int index) const {
    CheckIndex(index);
    Node* current = head_.Get();
    for (int i = 0; i < index; ++i)
        current = current->next.Get();
    return current;
}

template <class T>
void LinkedList<T>::Clear() {
    // Разрываем цепочку перед удалением узла, чтобы не углублять стек.
    while (head_) {
        UnqPtr<Node> current(std::move(head_));
        head_ = std::move(current->next);
    }
    tail_ = nullptr;
    length_ = 0;
}

template <class T>
const T& LinkedList<T>::GetFirst() const {
    if (length_ == 0)
        throw std::out_of_range("List is empty");
    return head_->data;
}

template <class T>
const T& LinkedList<T>::GetLast() const {
    if (length_ == 0)
        throw std::out_of_range("List is empty");
    return tail_->data;
}

template <class T>
const T& LinkedList<T>::Get(int index) const {
    return GetNode(index)->data;
}

template <class T>
LinkedList<T> LinkedList<T>::GetSubList(int startIndex, int endIndex) const {
    if (startIndex < 0 || endIndex < 0 ||
        endIndex >= length_ || startIndex > endIndex)
        throw std::out_of_range("Invalid range");
    LinkedList<T> result;
    Node* current = GetNode(startIndex);
    for (int i = startIndex; i <= endIndex; ++i) {
        result.Append(current->data);
        current = current->next.Get();
    }
    return result;
}

template <class T>
int LinkedList<T>::GetLength() const {
    return length_;
}

template <class T>
void LinkedList<T>::Append(const T& item) {
    auto newNode = UnqPtr<Node>::Make(item);
    Node* added = newNode.Get();
    if (length_ == 0) {
        head_ = std::move(newNode);
    }
    else {
        tail_->next = std::move(newNode);
    }
    tail_ = added;
    ++length_;
}

template <class T>
void LinkedList<T>::Prepend(const T& item) {
    auto newNode = UnqPtr<Node>::Make(item);
    newNode->next = std::move(head_);
    head_ = std::move(newNode);
    if (length_ == 0)
        tail_ = head_.Get();
    ++length_;
}

template <class T>
void LinkedList<T>::InsertAt(const T& item, int index) {
    if (index < 0 || index > length_)
        throw std::out_of_range("Index is out of range");

    if (index == 0) {
        Prepend(item);
        return;
    }
    if (index == length_) {
        Append(item);
        return;
    }
    Node* previous = GetNode(index - 1);
    auto newNode = UnqPtr<Node>::Make(item);
    newNode->next = std::move(previous->next);
    previous->next = std::move(newNode);
    ++length_;
}

template <class T>
void LinkedList<T>::PopFront() {
    if (length_ == 0)
        throw std::out_of_range("List is empty");
    UnqPtr<Node> old(std::move(head_));
    head_ = std::move(old->next);
    if (!head_) tail_ = nullptr;
    --length_;
}

template <class T>
void LinkedList<T>::Swap(LinkedList<T>& other) noexcept {
    head_.Swap(other.head_);
    std::swap(tail_, other.tail_);
    std::swap(length_, other.length_);
}

template <class T>
LinkedList<T> LinkedList<T>::Concat(const LinkedList<T>& list) const {
    LinkedList<T> result(*this);
    Node* current = list.head_.Get();
    while (current != nullptr) {
        result.Append(current->data);
        current = current->next.Get();
    }
    return result;
}

template <class T>
T LinkedList<T>::operator[](int index) const {
    return Get(index);
}
