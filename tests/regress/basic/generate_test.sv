module generate_test;
    wire a, b;
    wire y_if, y_for;
    assign a = 1'b1;
    assign b = 1'b0;

    // if-generate
    generate
        if (1) begin : gif
            assign y_if = a & b;
        end
    endgenerate

    // for-generate: 简单复制
    genvar i;
    for (i = 0; i < 1; i = i + 1) begin : gfor
        assign y_for = a | b;
    end
endmodule
