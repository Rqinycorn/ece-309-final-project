# Design Log
Uses instructor's reference P2 and P3 code

# LRU cache
GET hit on middle node (X), with P right before it and N afterwards. unlink(X) sets P->next = N and N->prev = P, then clears X->prev and X->next. push_front(X) sets X->prev = nullptr, X->next = head_, head_->prev = X, and head_ = X
PUT evicts the cache when full and gives a new key. victim = tail_. unlink(victim) sets victim->prev->next = nullptr and tail_ = victim->prev. Then we erase victim->key and delete the node and count. We also make a new node which gets put in with push_front: node->next = head_, head_->prev = node, head_ = node, then map_[K] = node.
LRU cache uses a fixed set of pointer writes, so GET and PUT are both O(1).

## Heap/top_k
top_k keeps a min-heap (a maximum of k items) with the smallest the "best" k put at the top. Each item uses a single check against the best and then uses a max of one pop and one push, each one costs O(log k) since the heap never grows past k. Popping at the end is O(k log k). So we work with O(n log k) versus O(n log n) for a full sort. On random data most items lose the comparison with the top once the heap fills with large values, so they're skipped right away.
When tested using 100k randomly genned numbers, top_k with k = 10 took 12.1ms and std::sort took 90ms.

## BST
Test printed height = 1000 after inserting 1000 ids in order, and 25 after using shuffled.
Mem store assigns ids 1..2..3.., which means every new id is now the largest in the tree. Insert always pushes further right which means the linked list tree has height n. find has to step through each part of the chain, which makes it O(n) instead of O(log n): finding m1000 has to check through each of the 1000 nodes.
The shuffled height of 25 is about 2.5 times log2(1000) which is expected.
We COULD fix this using a self-balancing tree, an AVL tree stores the height per node and then rotates after each insert/remove. This lets us keep the height under about 1.44 log2 n which would be 14 for 1000 nodes.

## Graph
DFS needs three colors because "visited" can mean two things. A gray node is still on the current path, so reaching it again means a cycle. A black node is finished, so reaching it again just means two skills share a requirement. Two colors can't tell them apart.
Take the diamond: a requires b and c, and b and c both require d. DFS from a goes to b, then d, finishes both, then goes to c. c has an edge to d, which is already visited, so a two-color version reports a cycle that isn't there. With three colors d is black at that point and gets skipped, giving d, b, c, a.
I store colors as 0, 1, 2 in an unordered_map and keep a path vector. When an edge hits a gray node, the message is the path from that node to the end, then the node again. Nodes are popped off the path when they turn black, so finished nodes never end up in a cycle message.

## Index
Average time per two-word query over 20 queries. Each generated document has 8 words from a 500-word vocabulary.
100 documents: index 0.028 ms, linear scan 3.89 ms
1,000 documents: index 0.094 ms, linear scan 45.9 ms
5,000 documents: index 0.43 ms, linear scan 220 ms
The linear scan re-reads every document on every query, so 50 times more documents took about 57 times longer. The index only reads the query words' posting lists. Its time still rises because with a fixed vocabulary each list holds about n/60 documents, but at 5,000 documents a query touches around 160 postings instead of 5,000 documents.

## Threat model
The default chain blocks chaining, redirection, sudo, and rm -rf, and any program not on the allowlist. git, make, g++, and python3 prompt for permission from the user and even though the rate limit stop any loops, it can still use python3 -c to run any custom code which will bypass other checks.

## What I'd do differently
My BST's insert, find, and remove are loops, but destroy, height_of, and in_order are recursive, so on the degenerate tree the recursion is as deep as the number of memories. I'd change destroy, height_of, and in_order by making it an AVL tree so the depth stays at log n.