// Purpose: Store geometry, center and alternate actions, labels and neighbors.
package wine.dawn.padboard;

final class Key {
    final int x, y, width;
    final String[] values, labels;
    final int[] neighbors;

    Key(int x, int y, int width, String[] values, String[] labels, int[] neighbors) {
        this.x = x;
        this.y = y;
        this.width = width;
        this.values = values;
        this.labels = labels;
        this.neighbors = neighbors;
    }
}
