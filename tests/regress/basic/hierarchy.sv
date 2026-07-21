// 子模块: 半加器
module half_adder (
    input  wire a,
    input  wire b,
    output wire s,
    output wire c
);
    assign s = a ^ b;
    assign c = a & b;
endmodule

// 顶层: 使用两个半加器构建全加器
module full_adder (
    input  wire a,
    input  wire b,
    input  wire cin,
    output wire s,
    output wire cout
);
    wire s1, c1, c2;

    half_adder ha1 (.a(a), .b(b), .s(s1), .c(c1));
    half_adder ha2 (.a(s1), .b(cin), .s(s), .c(c2));

    assign cout = c1 | c2;
endmodule
